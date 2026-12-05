#include "string_input_popup.h"

#include "catacharset.h"
#include "char_validity_check.h"
#include "ime.h"
#include "input.h"
#include "output.h"
#include "point.h"
#include "translations.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/menu_style.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"
#include "uistate.h"
#include "wcwidth.h"

#include <optional>

#if defined(TILES)
#    include "sdl_wrappers.h"
#endif

#if defined(__ANDROID__)
#    include "options.h"
#    include "sdltiles.h"

#    include <SDL3/SDL.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <vector>

string_input_popup::string_input_popup()
    : _title_color(menu_style::text()),
      _desc_color(menu_style::description()),
      _string_color(menu_style::text()),
      _cursor_color(menu_style::selected()) {}

string_input_popup::~string_input_popup() = default;

void string_input_popup::create_window() {
    if (_max_length <= 0) { _max_length = _width; }
    if (_max_length <= 0) { _max_length = 1024; }
    const int max_width = std::min(TERMX, FULL_SCREEN_WIDTH);
    const int title_width = utf8_width(_title, true);
    const int field_width = _width > 0 ? std::clamp(_width, 2, max_width - 5) : max_width - 5;
    const int width = std::min(max_width, std::max({42, field_width + 5, title_width + 4}));
    const int text_width = width - 3;
    frame_title = _title;
    description_lines.clear();
    if (title_width > width - 4 || _title.find('\n') != std::string::npos) {
        frame_title.clear();
        description_lines = foldstring(colorize(_title, _title_color), text_width);
    }
    if (!_description.empty()) {
        auto lines = foldstring(_description, text_width);
        description_lines.insert(description_lines.end(), lines.begin(), lines.end());
    }
    auto actions = std::vector<action_hint>{
        {"TEXT.CONFIRM", to_translation("Accept")}, {"TEXT.QUIT", to_translation("Cancel")}};
    if (!_identifier.empty()) { actions.push_back({"HISTORY_UP", to_translation("History")}); }
    hints = format_action_hints(*ctxt, actions, width - 2);
    if (static_cast<int>(description_lines.size() + hints.size()) > TERMY - 3) {
        actions.push_back({"TEXT.PAGE_UP", to_translation("Prompt up")});
        actions.push_back({"TEXT.PAGE_DOWN", to_translation("Prompt down")});
        hints = format_action_hints(*ctxt, actions, width - 2);
    }
    description_rows = std::min<
        int>(description_lines.size(), std::max(0, TERMY - 3 - static_cast<int>(hints.size())));
    text_viewport::scroll(description_offset, 0, description_lines.size(), description_rows);
    const int height = description_rows + hints.size() + 3;
    const point origin((TERMX - width) / 2, (TERMY - height) / 2);
    w_full = catacurses::newwin(height, width, origin);
    w_title_and_entry =
        catacurses::newwin(1, field_width + 1, origin + point(2, description_rows + 1));
    _startx = 0;
    _starty = 0;
    _endx = field_width;
}

void string_input_popup::create_context() {
    ctxt_ptr = std::make_unique<input_context>("STRING_INPUT");
    ctxt = ctxt_ptr.get();
    ctxt->register_action("TEXT.QUIT");
    ctxt->register_action("TEXT.CONFIRM");
    if (!_identifier.empty()) {
        ctxt->register_action("HISTORY_UP");
        ctxt->register_action("HISTORY_DOWN");
    }
    ctxt->register_action("TEXT.LEFT");
    ctxt->register_action("TEXT.RIGHT");
    ctxt->register_action("TEXT.CLEAR");
    ctxt->register_action("TEXT.BACKSPACE");
    ctxt->register_action("TEXT.HOME");
    ctxt->register_action("TEXT.END");
    ctxt->register_action("TEXT.DELETE");
#if defined(TILES)
    ctxt->register_action("TEXT.PASTE");
#endif
    ctxt->register_action("TEXT.INPUT_FROM_FILE");
    ctxt->register_action("HELP_KEYBINDINGS");
    ctxt->register_action("TEXT.PAGE_UP", to_translation("Page prompt description up"));
    ctxt->register_action("TEXT.PAGE_DOWN", to_translation("Page prompt description down"));
    ctxt->register_action("SCROLL_UP");
    ctxt->register_action("SCROLL_DOWN");
    ctxt->register_action("NUMPAD_6");
    ctxt->register_action("ANY_INPUT");
}

void string_input_popup::show_history(utf8_wrapper& ret) {
    if (_identifier.empty()) { return; }
    std::vector<std::string>& hist = uistate.gethistory(_identifier);
    uilist hmenu;
    hmenu.title = _("d: delete history");
    hmenu.allow_anykey = true;
    for (size_t h = 0; h < hist.size(); h++) { hmenu.addentry(h, true, -2, hist[h]); }
    if (!ret.empty()
        && (hmenu.entries.empty() || hmenu.entries[hist.size() - 1].txt != ret.str())) {
        hmenu.addentry(hist.size(), true, -2, ret.str());
    }

    if (!hmenu.entries.empty()) {
        hmenu.selected = hmenu.entries.size() - 1;

        hmenu.w_height_setup = [&]() -> int {
            // number of lines that make up the menu window: 2*border+entries
            int height = 2 + hmenu.entries.size();
            if (getbegy(w_full) < height) { height = std::max(getbegy(w_full), 4); }
            return height;
        };
        hmenu.w_x_setup = [&](int) -> int { return getbegx(w_full); };
        hmenu.w_y_setup = [&](const int height) -> int {
            return std::max(getbegy(w_full) - height, 0);
        };

        bool finished = false;
        do {
            hmenu.query();
            if (hmenu.ret >= 0 && hmenu.entries[hmenu.ret].txt != ret.str()) {
                ret = hmenu.entries[hmenu.ret].txt;
                if (static_cast<size_t>(hmenu.ret) < hist.size()) {
                    hist.erase(hist.begin() + hmenu.ret);
                    hist.push_back(ret.str());
                }
                _position = ret.size();
                finished = true;
            } else if (hmenu.ret == UILIST_UNBOUND && hmenu.keypress == 'd') {
                hist.clear();
                finished = true;
            } else if (hmenu.ret != UILIST_UNBOUND) {
                finished = true;
            }
        } while (!finished);
    }
}

void string_input_popup::add_to_history(const std::string& value) const {
    if (!_identifier.empty() && !value.empty()) {
        std::vector<std::string>& hist = uistate.gethistory(_identifier);
        if (hist.empty() || hist[hist.size() - 1] != value) { hist.push_back(value); }
    }
}

void string_input_popup::update_input_history(utf8_wrapper& ret, bool up) {
    if (_identifier.empty()) { return; }

    std::vector<std::string>& hist = uistate.gethistory(_identifier);

    if (hist.empty()) { return; }

    if (hist.size() >= _hist_max_size) {
        hist.erase(hist.begin(), hist.begin() + (hist.size() - _hist_max_size));
    }

    if (up) {
        if (_hist_str_ind >= static_cast<int>(hist.size())) {
            return;
        } else if (_hist_str_ind == 0) {
            _session_str_entered = ret.str();

            // avoid showing the same result twice (after reopen filter window without reset)
            if (hist.size() > 1 && _session_str_entered == hist.back()) { _hist_str_ind += 1; }
        }
    } else {
        if (_hist_str_ind == 1) {
            ret = _session_str_entered;
            _position = ret.length();
            // show initial string entered and 'return'
            _hist_str_ind = 0;
            return;
        } else if (_hist_str_ind == 0) {
            return;
        }
    }

    _hist_str_ind += up ? 1 : -1;
    ret = hist[hist.size() - _hist_str_ind];
    _position = ret.length();
}

void string_input_popup::draw(
    ui_adaptor* const ui, const utf8_wrapper& ret, const utf8_wrapper& edit) {
    if (!custom_window) {
        werase(w_full);
        werase(w_title_and_entry);
        menu_style::draw_frame(w_full, frame_title, BORDER_COLOR, _title_color);
        text_viewport::
            draw(w_full, point(1, 1), getmaxx(w_full) - 3, description_rows, description_lines,
                 description_offset, _desc_color);
        mvwputch(w_full, point(1, description_rows + 1), menu_style::description(), '[');
        mvwputch(w_full, point(_endx + 3, description_rows + 1), menu_style::description(), ']');
        draw_action_hints(w_full, point(1, description_rows + 2), hints, hints.size());
        wnoutrefresh(w_full);
    }

    const int scrmax = std::max(0, _endx - _startx);
    const int text_width = ret.display_width();
    auto caret = utf8_wrapper();
    int caret_start = _position;
    if (static_cast<size_t>(_position) < ret.length()) {
        caret = ret.substr(_position, 1);
        while (caret_start > 0 && caret.display_width() == 0) {
            --caret_start;
            caret = ret.substr(caret_start, _position - caret_start + 1);
        }
    }
    const int caret_x = ret.substr(0, caret_start).display_width();
    const int caret_end = caret_x + caret.display_width();
    const int margin = std::min(10, scrmax / 5);
    shift = std::clamp(shift, 0, std::max(0, text_width - scrmax));
    if (caret_x < shift + margin) {
        shift = std::max(0, caret_x - margin);
    } else if (caret_end > shift + scrmax - margin) {
        shift = std::max(0, std::min(caret_end + margin, text_width) - scrmax);
    }
    const auto prefix = ret.substr_display(0, shift);
    if (static_cast<int>(prefix.display_width()) != shift) {
        // A wide character cannot be split at the left edge of the field.
        shift = prefix.display_width() + ret.substr(prefix.length(), 1).display_width();
    }
    // remove the scrolled out of view part from the input string
    const utf8_wrapper ds(ret.substr_display(shift, scrmax));
    int start_x_edit = _startx;
    // Clear the line
    mvwprintw(w_title_and_entry, point(_startx, _starty), std::string(std::max(0, scrmax), ' '));
    // Print the whole input string in default color
    mvwprintz(w_title_and_entry, point(_startx, _starty), _string_color, "%s", ds.c_str());
    size_t sx = ds.display_width();
    // Print the cursor in its own color
    point cursor_pos;
    if (!caret.empty()) {
        cursor_pos = point(_startx + caret_x - shift, _starty);
        mvwprintz(w_title_and_entry, cursor_pos, _cursor_color, "%s", caret.c_str());
        start_x_edit = cursor_pos.x;
    } else if (_max_length > 0 && ret.display_width() >= static_cast<size_t>(_max_length)) {
        cursor_pos = point(_startx + sx, _starty);
        mvwprintz(w_title_and_entry, cursor_pos, _cursor_color, " ");
        start_x_edit += sx;
        sx++; // don't override trailing ' '
    } else {
        cursor_pos = point(_startx + sx, _starty);
        mvwprintz(w_title_and_entry, cursor_pos, _cursor_color, "_");
        start_x_edit += sx;
        sx++; // don't override trailing '_'
    }
    if (static_cast<int>(sx) < scrmax) {
        // could be scrolled out of view when the cursor is at the start of the input
        size_t l = scrmax - sx;
        if (_max_length > 0) {
            if (ret.display_width() >= static_cast<size_t>(_max_length)) {
                l = 0; // no more input possible!
            } else if (_position == static_cast<int>(ret.length())) {
                // one '_' is already printed, formatted as cursor
                l = std::min<size_t>(l, _max_length - ret.display_width() - 1);
            } else {
                l = std::min<size_t>(l, _max_length - ret.display_width());
            }
        }
        if (l > 0) {
            mvwprintz(w_title_and_entry, point(_startx + sx, _starty), _underscore_color,
                      std::string(l, '_'));
        }
    }
    if (!edit.empty()) {
        const auto preview = edit.substr_display(0, std::max(0, _endx - start_x_edit + 1));
        mvwprintz(w_title_and_entry, point(start_x_edit, _starty), _cursor_color, "%s",
                  preview.c_str());
    }
    wnoutrefresh(w_title_and_entry);

    if (ui) {
        ui->set_cursor(w_title_and_entry, cursor_pos);
    } else {
        wmove(w_title_and_entry, cursor_pos);
        wnoutrefresh(w_title_and_entry);
    }
}

void string_input_popup::query(const bool loop, const bool draw_only) {
    query_string(loop, draw_only);
}

int string_input_popup::query_int(const bool loop, const bool draw_only) {
    return std::atoi(query_string(loop, draw_only).c_str());
}

int64_t string_input_popup::query_int64_t(const bool loop, const bool draw_only) {
    return std::atoll(query_string(loop, draw_only).c_str());
}

const std::string& string_input_popup::query_string(
    const bool loop, const bool draw_only, const bool printable) {
    if (!ctxt) { create_context(); }
    if (!custom_window && !w_full) {
        create_window();
        _position = -1;
    }

    std::optional<ime_sentry> sentry;
    if (!draw_only && loop) { sentry.emplace(); }
    utf8_wrapper ret(_text);
    utf8_wrapper edit(ctxt->get_edittext());
    if (_position == -1) { _position = ret.length(); }

    std::unique_ptr<ui_adaptor> ui;
    if (!draw_only && !custom_window) {
        ui = std::make_unique<ui_adaptor>();
        ui->position_from_window(w_full);
        ui->on_screen_resize([this](ui_adaptor& ui) {
            create_window();
            ui.position_from_window(w_full);
        });
        ui->on_redraw([&](ui_adaptor& ui) { draw(&ui, ret, edit); });
    }

    int ch = 0;

    _canceled = false;
    _confirmed = false;
    do {
        if (_position < 0) { _position = 0; }

        if (ui) {
            ui_manager::redraw();
        } else {
            draw(nullptr, ret, edit);
        }

        if (draw_only) { return _text; }

        const std::string action = ctxt->handle_input();
        const input_event ev = ctxt->get_raw_input();
        ch = ev.type == input_event_t::keyboard ? ev.get_first_input() : 0;
        _handled = true;

        if (callbacks[ch]) {
            if (callbacks[ch]()) { continue; }
        }

        if (action == "TEXT.QUIT") {
#if defined(__ANDROID__)
            if (get_option<bool>("ANDROID_AUTO_KEYBOARD")) {
                SDL_StopTextInput(get_sdl_window().get());
            }
#endif
            _text.clear();
            _position = -1;
            _canceled = true;
            return _text;
        } else if (action == "TEXT.CONFIRM"
                   || (action == "TEXT.RIGHT"
                       && !(edit.empty() && _position + 1 <= static_cast<int>(ret.size())))) {
            add_to_history(ret.str());
            _confirmed = true;
            _text = ret.str();
            if (!_hist_use_uilist) {
                _hist_str_ind = 0;
                _session_str_entered.erase(0);
            }
            return _text;
        } else if (action == "HISTORY_UP") {
            if (!_identifier.empty()) {
                if (edit.empty()) {
                    if (_hist_use_uilist) {
                        show_history(ret);
                    } else {
                        update_input_history(ret, true);
                    }
                }
            } else {
                _handled = false;
            }
        } else if (action == "HISTORY_DOWN") {
            if (!_identifier.empty()) {
                if (edit.empty() && !_hist_use_uilist) { update_input_history(ret, false); }
            } else {
                _handled = false;
            }

        } else if (action == "TEXT.RIGHT") {
            if (edit.empty() && _position + 1 <= static_cast<int>(ret.size())) { _position++; }
        } else if (action == "TEXT.LEFT") {
            if (edit.empty() && _position > 0) { _position--; }
        } else if (action == "TEXT.CLEAR") {
            _position = 0;
            ret.erase(0);
        } else if (action == "TEXT.BACKSPACE") {
            if (_position > 0 && _position <= static_cast<int>(ret.size())) {
                _position--;
                ret.erase(_position, 1);
            }
        } else if (action == "TEXT.HOME") {
            if (edit.empty()) { _position = 0; }
        } else if (action == "TEXT.END") {
            if (edit.empty()) { _position = ret.size(); }
        } else if (action == "TEXT.DELETE") {
            if (_position < static_cast<int>(ret.size())) { ret.erase(_position, 1); }
        } else if (action == "HELP_KEYBINDINGS" && ui) {
            ui->mark_resize();
        } else if (action == "SCROLL_UP") {
            text_viewport::
                scroll(description_offset, -1, description_lines.size(), description_rows);
        } else if (action == "SCROLL_DOWN") {
            text_viewport::
                scroll(description_offset, 1, description_lines.size(), description_rows);
        } else if (action == "PAGE_UP" || action == "TEXT.PAGE_UP") {
            text_viewport::scroll(
                description_offset, -description_rows, description_lines.size(), description_rows);
        } else if (action == "PAGE_DOWN" || action == "TEXT.PAGE_DOWN") {
            text_viewport::scroll(
                description_offset, description_rows, description_lines.size(), description_rows);
        } else if (action == "TEXT.PASTE" || action == "TEXT.INPUT_FROM_FILE"
                   || (action == "ANY_INPUT" && !ev.text.empty())) {
            // paste, input from file, or text input
            // bail out early if already at length limit
            if (_max_length <= 0 || ret.display_width() < static_cast<size_t>(_max_length)) {
                std::string entered;
                if (action == "TEXT.PASTE") {
#if defined(TILES)
                    if (edit.empty()) {
                        char* const clip = SDL_GetClipboardText();
                        if (clip) {
                            entered = clip;
                            SDL_free(clip);
                        }
                    }
#endif
                } else if (action == "TEXT.INPUT_FROM_FILE") {
                    if (edit.empty()) { entered = get_input_string_from_file(); }
                } else {
                    entered = ev.text;
                }
                if (!entered.empty()) {
                    utf8_wrapper insertion;
                    const char* str = entered.c_str();
                    int len = entered.length();
                    int width = ret.display_width();
                    while (len > 0) {
                        const uint32_t ch = UTF8_getch(&str, &len);
                        // Use mk_wcwidth to filter out control characters
                        if (_only_digits
                                ? ch == '-' || (ch >= '0' && ch <= '9')
                                : mk_wcwidth(ch) >= 0) {
                            const int newwidth = mk_wcwidth(ch);
                            // Filter out non-printable characters if necessary
                            if (printable && !is_char_allowed(ch)) { break; }
                            if (_max_length <= 0 || width + newwidth <= _max_length) {
                                insertion.append(utf8_wrapper(utf32_to_utf8(ch)));
                                width += newwidth;
                            } else {
                                break;
                            }
                        }
                    }
                    ret.insert(_position, insertion);
                    _position += insertion.length();
                    edit = utf8_wrapper();
                    ctxt->set_edittext(std::string());
                }
            }
        } else if (ev.edit_refresh) {
            edit = utf8_wrapper(ev.edit);
            ctxt->set_edittext(ev.edit);
        } else {
            _handled = false;
        }
    } while (loop);
    _text = ret.str();
    return _text;
}

string_input_popup& string_input_popup::window(const catacurses::window& w, point start, int endx) {
    if (!custom_window && this->w_full) {
        // default window already created
        return *this;
    }
    this->w_title_and_entry = w;
    _startx = start.x;
    _starty = start.y;
    _endx = endx;
    custom_window = true;
    this->w_full = catacurses::newwin(1, _endx - _startx, point(getbegx(w) + _startx, _starty));
    return *this;
}

string_input_popup& string_input_popup::context(input_context& ctxt) {
    ctxt_ptr.reset();
    this->ctxt = &ctxt;
    return *this;
}

void string_input_popup::edit(std::string& value) {
    only_digits(false);
    text(value);
    query();
    if (!canceled()) { value = text(); }
}

// NOLINTNEXTLINE(cata-no-long)
void string_input_popup::edit(long& value) {
    only_digits(true);
    text(std::to_string(value));
    query();
    if (!canceled()) { value = std::atol(text().c_str()); }
}

void string_input_popup::edit(int& value) {
    only_digits(true);
    text(std::to_string(value));
    query();
    if (!canceled()) { value = std::atoi(text().c_str()); }
}

string_input_popup& string_input_popup::text(const std::string& value) {
    _text = value;
    const auto u8size = utf8_wrapper(_text).size();
    if (_position < 0 || static_cast<size_t>(_position) > u8size) { _position = u8size; }
    return *this;
}
