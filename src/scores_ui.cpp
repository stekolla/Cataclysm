#include "scores_ui.h"

#include "achievement.h"
#include "color.h"
#include "cursesdef.h"
#include "event_statistics.h"
#include "input.h"
#include "kill_tracker.h"
#include "output.h"
#include "point.h"
#include "stats_tracker.h"
#include "translations.h"
#include "ui.h"
#include "ui/menu_style.h"
#include "ui/tab_navigation.h"
#include "ui_manager.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

static std::string get_achievements_text(const achievements_tracker& achievements) {
    std::string os;
    std::vector<const achievement*> valid_achievements = achievements.valid_achievements();
    valid_achievements.erase(
        std::remove_if(valid_achievements.begin(), valid_achievements.end(),
                       [&](const achievement* a) { return achievements.is_hidden(a); }),
        valid_achievements.end());
    using sortable_achievement =
        std::tuple<achievement_completion, std::string, const achievement*>;
    std::vector<sortable_achievement> sortable_achievements;
    std::transform(
        valid_achievements.begin(), valid_achievements.end(),
        std::back_inserter(sortable_achievements), [&](const achievement* ach) {
            achievement_completion comp = achievements.is_completed(ach->id);
            return std::make_tuple(comp, ach->name().translated(), ach);
        });
    std::sort(sortable_achievements.begin(), sortable_achievements.end(), localized_compare);
    for (const sortable_achievement& ach : sortable_achievements) {
        os += achievements.ui_text_for(std::get<const achievement*>(ach)) + "\n";
    }
    if (valid_achievements.empty()) { os += _("This game has no valid achievements.\n"); }
    os += _("Note that only achievements that existed when you started this game and still "
            "exist now will appear here.");
    return os;
}

static std::string get_scores_text(stats_tracker& stats) {
    std::string os;
    std::vector<const score*> valid_scores = stats.valid_scores();
    for (const score* scr : valid_scores) { os += scr->description(stats) + "\n"; }
    if (valid_scores.empty()) { os += _("This game has no valid scores.\n"); }
    os += _("\nNote that only scores that existed when you started this game and still exist now "
            "will appear here.");
    return os;
}

void show_scores_ui(
    const achievements_tracker& achievements, stats_tracker& stats, const kill_tracker& kills) {
    catacurses::window w;

    enum tab_mode { achievements_tab, scores_tab, kills_tab };
    tab_navigation tabs(
        {{achievements_tab, _("ACHIEVEMENTS")}, {scores_tab, _("SCORES")}, {kills_tab, _("KILLS")}});
    input_context ctxt("SCORES");
    ctxt.register_cardinal();
    ctxt.register_action("PAGE_UP");
    ctxt.register_action("PAGE_DOWN");
    ctxt.register_action("QUIT");
    ctxt.register_action("PREV_TAB");
    ctxt.register_action("NEXT_TAB");
    ctxt.register_action("HELP_KEYBINDINGS");

    catacurses::window w_view;
    scrolling_text_view view(w_view);
    std::optional<menu_style::menu_layout> layout;
    const auto refresh_view = [&] {
        switch (*tabs.active()) {
            case achievements_tab:
                view.set_text(get_achievements_text(achievements));
                break;
            case scores_tab:
                view.set_text(get_scores_text(stats));
                break;
            case kills_tab:
                view.set_text(kills.get_kills_text());
                break;
        }
    };

    ui_adaptor ui;
    const auto& init_windows = [&](ui_adaptor& ui) {
        w = new_centered_win(TERMY - 2, std::min(TERMX, FULL_SCREEN_WIDTH));
        layout = menu_style::calculate_menu_layout(
            {.width = getmaxx(w), .height = getmaxy(w), .top = 0, .primary_tabs = true});
        if (layout) {
            const auto& region = layout->panes.front().interior;
            const bool needs_reflow = !w_view || getmaxx(w_view) != layout->width - 1;
            w_view = catacurses::
                newwin(region.height, layout->width - 1, point(getbegx(w), getbegy(w) + region.y));
            if (needs_reflow) { refresh_view(); }
        }
        ui.position_from_window(w);
    };
    ui.on_screen_resize(init_windows);
    // initialize explicitly here since w_view is used before first redraw
    init_windows(ui);

    ui.on_redraw([&](const ui_adaptor&) {
        if (!layout) { return menu_style::draw_unavailable(w); }
        werase(w);
        menu_style::draw_menu(w, *layout, {});
        menu_style::draw_menu_tabs(w, *layout, tabs);
        wnoutrefresh(w);

        view.draw(c_white);
    });

    while (true) {
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if (action == "CONFIRM" || action == "QUIT") { break; }
        if (!layout) { continue; }
        if (action == "RIGHT" || action == "NEXT_TAB" || action == "LEFT" || action == "PREV_TAB") {
            tabs.cycle(action == "RIGHT" || action == "NEXT_TAB");
            refresh_view();
        } else if (action == "DOWN") {
            view.scroll_down();
        } else if (action == "UP") {
            view.scroll_up();
        } else if (action == "PAGE_DOWN") {
            view.page_down();
        } else if (action == "PAGE_UP") {
            view.page_up();
        }
    }
}

void show_kills(kill_tracker& kills) {
    catacurses::window w;

    input_context ctxt("SCORES");
    ctxt.register_cardinal();
    ctxt.register_action("PAGE_UP");
    ctxt.register_action("PAGE_DOWN");
    ctxt.register_action("QUIT");
    ctxt.register_action("HELP_KEYBINDINGS");

    catacurses::window w_view;
    scrolling_text_view view(w_view);

    ui_adaptor ui;
    const auto& init_windows = [&](ui_adaptor& ui) {
        w = new_centered_win(TERMY - 2, FULL_SCREEN_WIDTH);
        w_view =
            catacurses::newwin(getmaxy(w) - 4, getmaxx(w) - 1, point(getbegx(w), getbegy(w) + 3));
        ui.position_from_window(w);
        view.set_text(kills.get_kills_text());
    };
    ui.on_screen_resize(init_windows);
    // initialize explicitly here since w_view is used before first redraw
    init_windows(ui);

    ui.on_redraw([&](const ui_adaptor&) {
        werase(w);
        draw_border(w);
        wnoutrefresh(w);
        view.draw(c_white);
    });

    while (true) {
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if (action == "DOWN") {
            view.scroll_down();
        } else if (action == "UP") {
            view.scroll_up();
        } else if (action == "PAGE_DOWN") {
            view.page_down();
        } else if (action == "PAGE_UP") {
            view.page_up();
        } else if (action == "CONFIRM" || action == "QUIT") {
            break;
        }
    }
}
