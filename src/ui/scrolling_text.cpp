#include "ui/scrolling_text.h"

#include "input.h"
#include "output.h"
#include "point.h"
#include "translations.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/menu_style.h"
#include "ui/text_grid.h"
#include "ui_manager.h"

#include <algorithm>
#include <optional>
#include <vector>

void show_scrolling_text(
    const std::string& context, const std::string& title, const std::string& text) {
    input_context input(context);
    input.register_updown();
    for (const auto* action : {"PAGE_UP", "PAGE_DOWN", "QUIT", "HELP_KEYBINDINGS"}) {
        input.register_action(action);
    }
    text_grid frame;
    text_grid body;
    scrolling_text_view view(body);
    std::optional<menu_style::menu_layout> layout;
    std::vector<std::string> hints;
    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        const auto width = std::min(92, TERMX);
        hints = format_action_hints(
            input,
            {{"QUIT", to_translation("Back")},
             {"UP", to_translation("Scroll up")},
             {"DOWN", to_translation("Scroll down")},
             {"PAGE_UP", to_translation("Page up")},
             {"PAGE_DOWN", to_translation("Page down")},
             {"HELP_KEYBINDINGS", to_translation("Help")}},
            menu_style::menu_text_width(width));
        layout = menu_style::calculate_menu_layout(
            {.width = width, .height = TERMY - 2, .footer_rows = static_cast<int>(hints.size())});
        frame = new_centered_win(TERMY - 2, width);
        if (layout) {
            const auto& region = layout->panes.front().interior;
            // The scrolling view draws the left edge or replaces it with its scrollbar.
            const bool reflow = !body || body.width() != width - 1;
            body = text_grid(frame.origin() + point(0, region.y), point(width - 1, region.height));
            if (reflow) { view.set_text(text); }
        }
        adaptor.position_from_window(frame);
    });
    ui.on_redraw([&](const ui_adaptor&) {
        if (!layout) { return menu_style::draw_unavailable(frame); }
        frame.clear();
        menu_style::draw_menu(frame, *layout, title);
        draw_action_hints(frame, menu_style::origin(layout->footer), hints, layout->footer.height);
        frame.present();
        view.draw(menu_style::description());
    });
    ui.mark_resize();
    while (true) {
        ui_manager::redraw();
        const auto action = input.handle_input();
        if (action == "QUIT") { return; }
        if (action == "HELP_KEYBINDINGS") { ui.mark_resize(); }
        if (!layout) { continue; }
        if (action == "UP") {
            view.scroll_up();
        } else if (action == "DOWN") {
            view.scroll_down();
        } else if (action == "PAGE_UP") {
            view.page_up();
        } else if (action == "PAGE_DOWN") {
            view.page_down();
        }
    }
}
