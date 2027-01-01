#include "popup.h"

#include "cached_options.h"
#include "catacharset.h"
#include "ime.h"
#include "input.h"
#include "output.h"
#include "sdl_wrappers.h"
#include "ui/action_hints.h"
#include "ui/menu_style.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"

#if !defined(TILES)
#    include "ui/headless_input.h"
#endif

#include <algorithm>
#include <array>
#include <memory>

query_popup::query_popup()
    : cur(0),
      default_text_color(menu_style::text()),
      anykey(false),
      cancel(false),
      ontop(false),
      fullscr(false) {}

query_popup& query_popup::context(const std::string& cat) {
    invalidate_ui();
    category = cat;
    return *this;
}

query_popup& query_popup::option(const std::string& opt) {
    invalidate_ui();
    options.emplace_back(opt, [](const input_event&) { return true; });
    return *this;
}

query_popup& query_popup::option(
    const std::string& opt, const std::function<bool(const input_event&)>& filter) {
    invalidate_ui();
    options.emplace_back(opt, filter);
    return *this;
}

query_popup& query_popup::allow_anykey(bool allow) {
    if (anykey != allow) { invalidate_ui(); }
    anykey = allow;
    return *this;
}

query_popup& query_popup::allow_cancel(bool allow) {
    if (cancel != allow) { invalidate_ui(); }
    cancel = allow;
    return *this;
}

query_popup& query_popup::on_top(bool top) {
    invalidate_ui();
    ontop = top;
    return *this;
}

query_popup& query_popup::full_screen(bool full) {
    invalidate_ui();
    fullscr = full;
    return *this;
}

query_popup& query_popup::cursor(size_t pos) {
    // Change does not affect cache, do not invalidate window
    cur = pos;
    return *this;
}

query_popup& query_popup::default_color(const nc_color& d_color) {
    default_text_color = d_color;
    return *this;
}

std::vector<std::vector<std::string>> query_popup::fold_query(
    const std::string& category, const std::vector<query_option>& options, const int max_width,
    const int horz_padding) {
    input_context ctxt(category);

    std::vector<std::vector<std::string>> folded_query;
    folded_query.emplace_back();

    int query_cnt = 0;
    int query_width = 0;
    for (const auto& opt : options) {
        const auto& name = ctxt.get_action_name(opt.action);
        const auto desc = " " + ctxt.get_desc(opt.action, name, opt.filter) + " ";
        const int this_query_width = utf8_width(desc, true) + horz_padding;
        ++query_cnt;
        query_width += this_query_width;
        if (query_width > max_width + horz_padding) {
            if (query_cnt == 1) {
                // Each line has at least one query, so keep this query in the current line
                folded_query.back().emplace_back(desc);
                folded_query.emplace_back();
                query_cnt = 0;
                query_width = 0;
            } else {
                // Wrap this query to the next line
                folded_query.emplace_back();
                folded_query.back().emplace_back(desc);
                query_cnt = 1;
                query_width = this_query_width;
            }
        } else {
            folded_query.back().emplace_back(desc);
        }
    }

    if (folded_query.back().empty()) { folded_query.pop_back(); }

    return folded_query;
}

void query_popup::invalidate_ui() const {
    message_offset = 0;
    if (win) {
        win = {};
        folded_msg.clear();
        buttons.clear();
    }
    std::shared_ptr<ui_adaptor> ui = adaptor.lock();
    if (ui) { ui->mark_resize(); }
}

constexpr int border_width = 1;

namespace {
constexpr auto text_up = "TEXT_SCROLL_UP";
constexpr auto text_down = "TEXT_SCROLL_DOWN";
} // namespace

void query_popup::init() const {
    constexpr int horz_padding = 2;
    const int max_line_width = std::max(2, std::min(TERMX, FULL_SCREEN_WIDTH) - border_width * 2);

    folded_msg = foldstring(text, max_line_width - 1);

    // Fold query buttons
    const auto& folded_query = fold_query(category, options, max_line_width, horz_padding);

    // Calculate size of message part
    int msg_width = 2;

    for (const auto& line : folded_msg) { msg_width = std::max(msg_width, utf8_width(line, true)); }

    // Calculate width with query buttons
    for (const auto& line : folded_query) {
        if (!line.empty()) {
            int button_width = 0;
            for (const auto& opt : line) { button_width += utf8_width(opt, true); }
            msg_width = std::
                max(msg_width, button_width + horz_padding * static_cast<int>(line.size() - 1));
        }
    }
    const int height_limit = fullscr ? std::min(TERMY, FULL_SCREEN_HEIGHT) : TERMY;
    const int inner_height = height_limit - 2;
    const int message_height = folded_msg.size();
    const int query_height = folded_query.size();
    hints.clear();
    const auto make_hints = [&](bool overflow, int width) {
        const input_context ctxt(category);
        auto actions = std::vector<action_hint>{};
        if (!options.empty()) { actions.push_back({"CONFIRM", to_translation("Select")}); }
        if (cancel) {
            actions.push_back(
                {"QUIT", options.empty() ? to_translation("Close") : to_translation("Back")});
        }
        if (overflow && (anykey || cancel || !options.empty())) {
            actions.push_back({options.empty() ? "UP" : text_up, to_translation("Scroll up")});
            actions.push_back(
                {options.empty() ? "DOWN" : text_down, to_translation("Scroll down")});
        }
        hints = format_action_hints(ctxt, actions, width);
        if (anykey && options.empty() && !cancel) {
            auto close =
                foldstring(overflow ? _("Any other key closes") : _("Any key closes"), width);
            hints.insert(hints.end(), close.begin(), close.end());
        }
    };
    const int hint_width =
        fullscr ? max_line_width : std::min(max_line_width, std::max(msg_width, 36));
    make_hints(false, hint_width);
    for (const auto& line : hints) { msg_width = std::max(msg_width, utf8_width(line, true)); }
    const bool overflow =
        message_height + query_height * 2 + static_cast<int>(hints.size()) > inner_height;
    if (overflow && (anykey || cancel || !options.empty())) {
        make_hints(true, max_line_width);
        msg_width = max_line_width;
        folded_msg = foldstring(text, msg_width - 1);
    }
    msg_width = std::min(msg_width, max_line_width);
    const int hint_rows = hints.size();
    const int button_spacing = overflow ? 1 : 2;
    button_rows = std::min(
        query_height * button_spacing,
        overflow && query_height > 0 ? std::max(1, (inner_height - hint_rows) / 3) : inner_height);
    message_rows =
        std::min<int>(folded_msg.size(), std::max(1, inner_height - button_rows - hint_rows));
    text_viewport::scroll(message_offset, 0, folded_msg.size(), message_rows);

    buttons.clear();
    int button_y = overflow ? 0 : 1;
    for (const auto& line : folded_query) {
        int button_width = 0;
        for (const auto& opt : line) { button_width += utf8_width(opt, true); }
        int button_x = std::
            max(0, msg_width - button_width - horz_padding * static_cast<int>(line.size() - 1));
        for (const auto& opt : line) {
            buttons.emplace_back(opt, point(button_x, button_y));
            button_x += utf8_width(opt, true) + horz_padding;
        }
        button_y += button_spacing;
    }

    const int win_width = fullscr ? max_line_width + 2 : msg_width + 2;
    const int win_height = fullscr ? height_limit : message_rows + button_rows + hint_rows + 2;
    const int win_x = (TERMX - win_width) / 2;
    const int win_y = ontop ? 0 : (TERMY - win_height) / 2;
    win = text_grid(point(win_x, win_y), point(win_width, win_height));

    std::shared_ptr<ui_adaptor> ui = adaptor.lock();
    if (ui) { ui->position_from_window(win); }
}

void query_popup::show() const {
    if (!win) { init(); }

    win.clear();
    menu_style::draw_frame(win, {}, BORDER_COLOR, menu_style::text());

    const int width = win.width() - 2;
    const bool message_overflows = static_cast<int>(folded_msg.size()) > message_rows;
    text_viewport::
        draw(win, point(1, 1), width - (message_overflows ? 1 : 0), message_rows, folded_msg,
             message_offset, default_text_color);

    const int first_button_row =
        cur < buttons.size() ? std::max(0, buttons[cur].pos.y + 1 - button_rows) : 0;
    for (size_t ind = 0; ind < buttons.size(); ++ind) {
        const auto col = ind == cur ? menu_style::selected() : menu_style::text();
        const auto& btn = buttons[ind];
        const int row = btn.pos.y - first_button_row;
        if (row >= 0 && row < button_rows) {
            trim_and_print(win, point(1 + btn.pos.x, 1 + message_rows + row), width - btn.pos.x,
                           col, btn.text);
        }
    }
    draw_action_hints(win, point(1, 1 + message_rows + button_rows), hints, hints.size());

    win.present();
}

std::shared_ptr<ui_adaptor> query_popup::create_or_get_adaptor(bool disable_below) {
    std::shared_ptr<ui_adaptor> ui = adaptor.lock();
    if (!ui) {
        if (disable_below) {
            ui = std::make_shared<ui_adaptor>(ui_adaptor::disable_uis_below{});
        } else {
            ui = std::make_shared<ui_adaptor>();
        }
        adaptor = ui;
        ui->on_redraw([this](const ui_adaptor&) { show(); });
        ui->on_screen_resize([this](ui_adaptor&) { init(); });
        ui->mark_resize();
    }
    return ui;
}

query_popup::result query_popup::query_once() {
    if (!anykey && !cancel && options.empty()) { return {false, "ERROR", {}}; }

    if (test_mode
#if !defined(TILES)
        && !headless_input::active()
#endif
    ) {
        return {false, "ERROR", {}};
    }

    std::shared_ptr<ui_adaptor> ui = create_or_get_adaptor();

    ui_manager::redraw();

    input_context ctxt(category);
    if (cancel || !options.empty()) { ctxt.register_action("HELP_KEYBINDINGS"); }
    if (!options.empty()) {
        ctxt.register_action("LEFT");
        ctxt.register_action("RIGHT");
        ctxt.register_action("CONFIRM");
        for (const auto& opt : options) { ctxt.register_action(opt.action); }
    }
    if (anykey) {
        ctxt.register_action("ANY_INPUT");
        // Mouse movement, button, and wheel
        ctxt.register_action("COORDINATE");
    }
    if (cancel) { ctxt.register_action("QUIT"); }
    const auto* scroll_up = options.empty() ? "UP" : text_up;
    const auto* scroll_down = options.empty() ? "DOWN" : text_down;
    const auto can_scroll = [&](const std::string& action) {
        return static_cast<int>(folded_msg.size()) > message_rows
            && std::ranges::none_of(options, [&](const query_option& option) {
                   return option.action == action;
               });
    };
    const bool scrolls_up = can_scroll(scroll_up);
    const bool scrolls_down = can_scroll(scroll_down);
    if (scrolls_up) { ctxt.register_action(scroll_up); }
    if (scrolls_down) { ctxt.register_action(scroll_down); }

    result res;
    // Assign outside construction of `res` to ensure execution order
    res.wait_input = !anykey;
    do {
        res.action = ctxt.handle_input();
        res.evt = ctxt.get_raw_input();
    } while (
        // Always ignore mouse movement
        (res.evt.type == input_event_t::mouse && res.evt.get_first_input() == MOUSE_MOVE) ||
        // Ignore window losing focus in SDL
        (res.evt.type == input_event_t::keyboard && res.evt.sequence.empty()));

    if ((scrolls_up && res.action == scroll_up) || (scrolls_down && res.action == scroll_down)) {
        const int delta = res.action == scroll_up ? -1 : 1;
        text_viewport::scroll(message_offset, delta, folded_msg.size(), message_rows);
        res.wait_input = true;
    } else if (cancel && res.action == "QUIT") {
        res.wait_input = false;
    } else if (res.action == "LEFT") {
        if (cur > 0) {
            --cur;
        } else {
            cur = options.size() - 1;
        }
    } else if (res.action == "RIGHT") {
        if (cur + 1 < options.size()) {
            ++cur;
        } else {
            cur = 0;
        }
    } else if (res.action == "CONFIRM") {
        if (cur < options.size()) {
            res.wait_input = false;
            res.action = options[cur].action;
        }
    } else if (res.action == "HELP_KEYBINDINGS") {
        // Keybindings may have changed, regenerate the UI
        init();
    } else {
        for (size_t ind = 0; ind < options.size(); ++ind) {
            if (res.action == options[ind].action) {
                cur = ind;
                if (options[ind].filter(res.evt)) {
                    res.wait_input = false;
                    break;
                }
            }
        }
    }

    return res;
}

query_popup::result query_popup::query() {
    ime_sentry sentry(ime_sentry::disable);

    std::shared_ptr<ui_adaptor> ui = create_or_get_adaptor();

    result res;
    do { res = query_once(); } while (res.wait_input);
    return res;
}

std::string query_popup::wait_text(const std::string& text, const nc_color& bar_color) {
    static const std::array<std::string, 4> phase_icons = {{"|", "/", "-", "\\"}};
    static size_t phase = phase_icons.size() - 1;
    phase = (phase + 1) % phase_icons.size();
    return string_format(" %s %s", colorize(phase_icons[phase], bar_color), text);
}

std::string query_popup::wait_text(const std::string& text) {
    return wait_text(text, c_light_green);
}

query_popup::result::result(): wait_input(false), action("ERROR") {}

query_popup::result::result(bool wait_input, const std::string& action, const input_event& evt)
    : wait_input(wait_input),
      action(action),
      evt(evt) {}

query_popup::query_option::query_option(
    const std::string& action, const std::function<bool(const input_event&)>& filter)
    : action(action),
      filter(filter) {}

query_popup::button::button(const std::string& text, point p): text(text), pos(p) {}

static_popup::static_popup() { ui = create_or_get_adaptor(); }

throbber_popup::throbber_popup(const std::string& msg): msg(msg) {
    on_top(true);
    ui = create_or_get_adaptor(true);
}

void throbber_popup::refresh() {
    static constexpr std::chrono::milliseconds update_interval(500);
    auto now = std::chrono::steady_clock::now();
    if (last_update + update_interval < now) {
        wait_message("%s", msg); // re-assign the message to advance the animation
        ui_manager::redraw();
        refresh_display();
        last_update = now;
#if defined(TILES)
        SDL_PumpEvents();
#endif // TILES
    }
}
