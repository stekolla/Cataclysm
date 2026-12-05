#include "ui/component_gallery.h"

#include "color.h"
#include "cursesdef.h"
#include "debug.h"
#include "input.h"
#include "item.h"
#include "output.h"
#include "point.h"
#include "popup.h"
#include "string_editor_window.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "string_utils.h"
#include "translations.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/catalogue_tree.h"
#include "ui/detail_list.h"
#include "ui/menu_style.h"
#include "ui/sectioned_summary.h"
#include "ui/settings_list.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"

#if defined(TILES)
#    include "character_preview.h"
#    include "npc.h"
#endif

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <initializer_list>
#include <locale>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {
constexpr auto gallery_context = "UI_COMPONENT_GALLERY";

using demonstration = std::pair<translation, void (*)()>;

void browse_demonstrations(const std::string& title, std::initializer_list<demonstration> demos) {
    uilist menu;
    menu.title = title;
    menu.filtering = false;
    menu.set_action_hints({{"CONFIRM", to_translation("Open")}, {"QUIT", to_translation("Back")}});
    for (const auto& [label, run] : demos) { menu.addentry(label.translated()); }
    while (true) {
        menu.query();
        if (menu.ret == UILIST_CANCEL) { return; }
        if (menu.ret < 0 || static_cast<std::size_t>(menu.ret) >= demos.size()) {
            debugmsg("UI component gallery returned an invalid selection: %d", menu.ret);
            return;
        }
        (demos.begin() + menu.ret)->second();
    }
}

void show_selection(uilist& menu) {
    const auto ui = menu.create_or_get_ui_adaptor();
    menu.query();
    if (menu.ret >= 0) {
        popup(_("Selected: %s"), menu.entries[menu.ret].txt);
    } else if (menu.ret != UILIST_CANCEL) {
        debugmsg("Gallery selection demo returned %d", menu.ret);
    }
}

void basic_selection() {
    uilist menu;
    menu.title = _("Basic selection menu");
    menu.filtering = false;
    menu.desc_enabled = true;
    menu.addentry_desc(0, true, 'a', _("First action"), _("Choose the first sample."));
    menu.addentry_desc(1, true, 'b', _("Second action"), _("Choose the second sample."));
    menu.addentry_desc(2, true, 0, _("Third action"), _("Select this without a direct key."));
    menu.addentry_desc(3, false, 0, _("Unavailable action"), _("This action cannot run."));
    menu.set_action_hints(
        {{"CONFIRM", to_translation("Select")}, {"QUIT", to_translation("Back")}});
    show_selection(menu);
}

void long_selection() {
    uilist menu;
    menu.title = _("Long selection menu");
    menu.filtering = false;
    for (int i = 0; i < 100; ++i) { menu.addentry(i, true, 0, _("Sample entry %03d"), i + 1); }
    menu.set_action_hints(
        {{"QUIT", to_translation("Back")},
         {"PAGE_UP", to_translation("Page up")},
         {"PAGE_DOWN", to_translation("Page down")},
         {"HOME", to_translation("First")},
         {"END", to_translation("Last")}});
    show_selection(menu);
}

void searchable_selection() {
    uilist menu;
    menu.title = _("Searchable selection menu");
    for (const auto& label :
         {to_translation("Apples"), to_translation("Batteries"), to_translation("Blankets"),
          to_translation("Books"), to_translation("Canteens"), to_translation("Flashlights"),
          to_translation("Medical supplies"), to_translation("Tools")}) {
        menu.addentry(label.translated());
    }
    menu.set_action_hints({{"FILTER", to_translation("Filter")}, {"QUIT", to_translation("Back")}});
    show_selection(menu);
}

void categorized_selection() {
    uilist menu;
    menu.title = _("Categorized selection menu");
    menu.addentry(_("Canteens"));
    menu.addentry(_("Flashlights"));
    menu.addentry(_("Batteries"));
    menu.addentry(_("Blankets"));
    menu.addentry(_("Medical supplies"));
    menu.set_groups(
        {{_("Travel"), {0, 1}},
         {_("Emergency and household supplies"), {2, 3, 4}},
         {_("Empty group"), {}}});
    menu.set_action_hints({{"FILTER", to_translation("Filter")}, {"QUIT", to_translation("Back")}});
    show_selection(menu);
}

void secondary_columns() {
    uilist menu;
    menu.title = _("Sample stock");
    menu.text = _("The secondary column shows the quantity.");
    menu.filtering = false;
    menu.w_width_setup = 48;
    menu.w_height_setup = 14;
    const std::array labels =
        {_("Batteries"), _("Medical supplies"), _("Tools"),
         _("Replacement components for equipment and household supplies"),
         _("Wide labels: 全角文字、漢字、かな、カナ、全角文字")};
    for (int i = 0; i < 40; ++i) {
        menu.addentry_col(
            i, true, 0, string_format(_("%s (bin %02d)"), labels[i % labels.size()], i + 1),
            i % 5 == 4 ? _("Long value: 全角文字、漢字、かな、カナ")
                       : string_format("%4d", (i + 1) * 12));
    }
    show_selection(menu);
}

auto long_description() -> std::string {
    return _(
        "This sample description is deliberately longer than the visible description area. "
        "It explains the setting in several sentences so you can verify that scrolling the "
        "description does not move the selection or shift the list. Look for the last "
        "sentence before moving to the next row.\n\n"
        "Use the separate description controls to scroll in both directions. "
        "A viewport resize should rewrap the text at the new width.\n\n"
        "End of the sample description.");
}

auto toggle(bool& value) -> settings_list::boolean {
    return {[&value] { return value; }, [&value](bool next) { value = next; }};
}

auto integer(int& value, int minimum, int maximum) -> settings_list::numeric {
    return {[&value] { return value; }, [&value](int next) { value = next; }, minimum, maximum};
}

auto editable_text(std::string& value, int limit = 256) -> settings_list::text {
    return {[&value] { return value; }, [&value](const std::string& next) { value = next; }, limit};
}

auto decimal(int& hundredths, int minimum, int maximum, int step, bool percent = false)
    -> settings_list::numeric_editor {
    const auto edit_value = [&hundredths] { return string_format("%.2f", hundredths / 100.0); };
    return {
        [edit_value, percent] {
            return percent ? string_format(_("%s%%"), edit_value()) : edit_value();
        },
        [&hundredths, minimum, maximum, step](int direction) {
            hundredths = std::clamp(hundredths + direction * step, minimum, maximum);
        },
        edit_value,
        [&hundredths, minimum, maximum](const std::string& text) -> std::optional<std::string> {
            std::istringstream input(text);
            input.imbue(std::locale::classic());
            double value = 0.0;
            if (!(input >> std::noskipws >> value) || !input.eof() || !std::isfinite(value)) {
                return _("Enter a decimal number using a period.");
            }
            if (value < minimum / 100.0 || value > maximum / 100.0) {
                return string_format(
                    _("Enter a value from %.2f to %.2f."), minimum / 100.0, maximum / 100.0);
            }
            hundredths = static_cast<int>(std::lround(value * 100));
            return std::nullopt;
        }};
}

void all_settings() {
    struct sample_settings {
        bool enabled = true;
        int difficulty = 1;
        int quantity = 10;
        int multiplier = 125;
        std::string name = _("Sample text");
    };
    sample_settings values;
    const std::array difficulty = {_("Easy"), _("Normal"), _("Hard")};
    settings_list menu(_("All settings controls"), gallery_context);
    menu.add_row({_("General settings"), settings_list::heading{}});
    menu.select(menu.add_row({_("Enabled"), toggle(values.enabled)}));
    menu.add_row(
        {_("Difficulty"),
         settings_list::enumeration{
             [&] { return difficulty[values.difficulty]; },
             [&](int direction) { values.difficulty = (values.difficulty + direction + 3) % 3; }}});
    menu.add_row({_("Quantity"), integer(values.quantity, 0, 100)});
    menu.add_row(
        {_("Quantity (arrows only)"),
         settings_list::stepper{
             [&] { return std::to_string(values.quantity); },
             [&](int direction) {
                 values.quantity = std::clamp(values.quantity + direction, 0, 100);
             }},
         [] { return _("This control changes one step at a time without opening an editor."); }});
    menu.add_row({_("Name"), editable_text(values.name)});
    menu.add_row({_("Status"), settings_list::read_only{[] { return _("Ready"); }}});
    menu.add_row({{}, settings_list::separator{}});
    const int group = menu.add_row({_("Advanced controls"), settings_list::category{true}});
    menu.add_row(
        {.label = _("Multiplier"),
         .value = decimal(values.multiplier, 50, 300, 5),
         .parent = group});
    menu.add_row({_("Reset sample values"), settings_list::action{[&] { values = {}; }}});
    menu.run();
}

void grouped_settings() {
    bool enabled = true;
    int quantity = 10;
    std::string name = _("Sample");
    std::array<int, 15> extra{};
    settings_list menu(_("Grouped settings"), gallery_context, {.max_rows = 9});
    const int general = menu.add_row(
        {_("General"), settings_list::category{true},
         [] { return _("Common settings, initially expanded."); }});
    menu.add_row({.label = _("Enabled"), .value = toggle(enabled), .parent = general});
    menu.add_row(
        {.label = _("Quantity"),
         .value = integer(quantity, 0, 100),
         .description = [] { return _("Number of samples in the general group."); },
         .parent = general});
    menu.add_row({.label = _("Name"), .value = editable_text(name), .parent = general});
    const int advanced = menu.add_row({_("Advanced"), settings_list::category{}});
    menu.add_row(
        {.label = _("Status"),
         .value = settings_list::read_only{[] { return _("Ready"); }},
         .parent = advanced});
    const int additional = menu.add_row(
        {_("Additional settings"), settings_list::category{},
         [] { return _("Expand this group to reveal enough rows to scroll."); }});
    for (std::size_t i = 0; i < extra.size(); ++i) {
        menu.add_row(
            {.label = string_format(_("Extra quantity %02d"), i + 1),
             .value = integer(extra[i], 0, 100),
             .parent = additional});
    }
    menu.select(general);
    menu.run();
}

void disabled_settings() {
    bool advanced = false;
    int multiplier = 125;
    settings_list menu(_("Disabled and dependent settings"), gallery_context);
    menu.select(menu.add_row(
        {_("Enable advanced mode"), toggle(advanced),
         [] { return _("Toggle this to make the multiplier editable immediately."); }}));
    menu.add_row(
        {.label = _("Advanced multiplier"),
         .value = decimal(multiplier, 50, 300, 5),
         .description =
             [&] {
                 return advanced ? _("Adjust this value in steps of 0.05.")
                                 : _("Enable advanced mode to edit this value.");
             },
         .enabled = [&] { return advanced; },
         .inspect_when_disabled = true});
    menu.add_row(
        {.label = _("Unavailable action"),
         .value = settings_list::action{[] { debugmsg("Disabled gallery action ran"); }},
         .enabled = [] { return false; }});
    menu.add_row({_("Current status"), settings_list::read_only{[] { return _("Ready"); }}});
    menu.run();
}

void numeric_settings() {
    int quantity = 10;
    int adjustment = -2;
    int multiplier = 125;
    int percentage = 7250;
    int increment = 5;
    settings_list menu(_("Numeric settings"), gallery_context);
    menu.select(menu.add_row(
        {_("Quantity"), integer(quantity, 0, 100),
         [] { return _("Whole number from 0 to 100."); }}));
    menu.add_row(
        {_("Signed adjustment"), integer(adjustment, -10, 10),
         [] { return _("Whole number from -10 to 10."); }});
    menu.add_row(
        {_("Multiplier"), decimal(multiplier, 50, 300, 5),
         [] { return _("Decimal from 0.50 to 3.00."); }});
    menu.add_row(
        {_("Percentage"), decimal(percentage, 0, 10000, 100, true),
         [] { return _("Enter the number without the percent sign."); }});
    menu.add_row(
        {_("Increment"), decimal(increment, 0, 100, 5),
         [] { return _("Left and Right adjust by 0.05."); }});
    menu.run();
}

void long_settings() {
    std::array<int, 48> quantities{};
    settings_list menu(_("Long settings list"), gallery_context);
    int group = -1;
    for (std::size_t i = 0; i < quantities.size(); ++i) {
        if (i > 0 && i % 12 == 0) {
            group = menu.add_row(
                {string_format(_("Group %d"), i / 12), settings_list::category{true}});
        }
        const auto label = string_format(_("Sample setting %02d"), i + 1);
        const auto parent = group < 0 ? std::nullopt : std::optional<int>(group);
        if (i % 3 == 2) {
            menu.add_row(
                {.label = label,
                 .value = settings_list::read_only{[] { return _("Ready"); }},
                 .parent = parent});
        } else {
            menu.add_row(
                {.label = label,
                 .value = integer(quantities[i], 0, 100),
                 .description = long_description,
                 .parent = parent});
        }
    }
    menu.run();
}

void tabbed_settings() {
    bool advanced = false;
    int mode = 0;
    int quantity = 10;
    int multiplier = 125;
    auto name = std::string(_("Sample text"));
    auto quantities = std::array<int, 30>{};
    const auto modes = std::array{_("Easy"), _("Normal"), _("Hard")};

    auto menu = settings_list(_("Tabbed settings"), gallery_context, {.max_rows = 12});
    const auto general = menu.add_page(_("General"));
    const auto details = menu.add_page(_("Advanced"));
    const auto additional = menu.add_page(_("Additional"));
    menu.add_page(_("Empty"));
    menu.add_row(general, {_("Enable advanced mode"), toggle(advanced), long_description});
    menu.add_row(
        general,
        {_("Difficulty"),
         settings_list::enumeration{
             [&] { return modes[mode]; },
             [&](int direction) { mode = (mode + direction + 3) % 3; }}});
    menu.add_row(general, {_("Quantity"), integer(quantity, 0, 100)});
    menu.add_row(general, {_("Name"), editable_text(name)});

    const auto category =
        menu.add_row(details, {_("Advanced controls"), settings_list::category{}});
    menu.add_row(
        details,
        {.label = _("Advanced multiplier"),
         .value = decimal(multiplier, 50, 300, 5),
         .description =
             [&] {
                 return advanced ? long_description()
                                 : _("Enable advanced mode on the General tab.");
             },
         .enabled = [&] { return advanced; },
         .inspect_when_disabled = true,
         .parent = category});

    for (std::size_t i = 0; i < quantities.size(); ++i) {
        menu.add_row(
            additional,
            {string_format(_("Sample setting %02d"), i + 1), integer(quantities[i], 0, 100),
             long_description});
    }
    menu.run();
}

void information_popup() {
    popup(_("This is an informational message. No settings have changed."));
}

auto confirm_sample(const std::string& message) -> std::string {
    return query_popup()
        .context("YESNOQUIT")
        .message("%s", message)
        .option("YES")
        .option("NO")
        .allow_cancel(true)
        .cursor(1)
        .query()
        .action;
}

void confirmation_popup() {
    const auto action = confirm_sample(_("Apply a sample change?"));
    if (action == "YES" || action == "NO") {
        popup(action == "YES" ? _("Sample change accepted.") : _("Sample change declined."));
    }
}

void multiple_choices() {
    const auto action =
        query_popup()
            .context("YESNOQUIT")
            .message("%s", _("Use the sample value, keep the current value, or cancel?"))
            .option("YES")
            .option("NO")
            .option("QUIT")
            .allow_cancel(true)
            .cursor(2)
            .query()
            .action;
    if (action == "YES" || action == "NO") {
        popup(action == "YES" ? _("Using the sample value.") : _("Keeping the current value."));
    }
}

void warning_popup() {
    query_popup()
        .message("%s", _("Warning: this is a sample message. Nothing will be deleted."))
        .default_color(c_light_red)
        .allow_anykey(true)
        .query();
}

auto sample_paragraphs(int count) -> std::string {
    std::string text;
    for (int i = 1; i <= count; ++i) {
        if (i > 1) { text += "\n\n"; }
        text += string_format(
            _("Paragraph %02d. This sample contains enough words to wrap at "
              "different widths. Use the numbered paragraphs to check which "
              "part of the text is visible."),
            i);
    }
    return text;
}

void long_popup() { popup("%s", sample_paragraphs(8)); }

void long_confirmation() { confirm_sample(sample_paragraphs(12)); }

void nested_confirmation() {
    while (confirm_sample(_("Open a second confirmation?")) == "YES") {
        const auto action = confirm_sample(
            _("Confirm the sample change? Escape returns to the first prompt."));
        if (action == "YES") {
            popup(_("Sample change accepted. No game data changed."));
            return;
        }
        if (action != "NO" && action != "QUIT") {
            debugmsg("Unexpected result from nested gallery confirmation: %s", action);
            return;
        }
    }
}

void modal_dialogs() {
    browse_demonstrations(
        _("Modal dialogs"),
        {
            {to_translation("Information message"), information_popup},
            {to_translation("Confirmation"), confirmation_popup},
            {to_translation("Multiple choices"), multiple_choices},
            {to_translation("Warning"), warning_popup},
            {to_translation("Long message"), long_popup},
            {to_translation("Nested confirmation"), nested_confirmation},
            {to_translation("Long message with responses"), long_confirmation},
        });
}

void single_line_editor() {
    string_input_popup editor;
    editor.title(_("Single-line editor"))
        .width(36)
        .max_length(256)
        .text(
            _("Café・日本語 — this value is longer than the field. Edit it or clear it entirely."));
    const auto& value = editor.query_string();
    if (editor.confirmed()) {
        popup(value.empty() ? _("Confirmed an empty value.")
                            : string_format(_("Confirmed: %s"), value));
    }
}

void long_text_prompt() {
    string_input_popup()
        .title(_("Edit the sample value"))
        .description(sample_paragraphs(12))
        .width(28)
        .max_length(256)
        .text(_("Sample"))
        .query_string();
}

void numeric_editor() {
    string_input_popup editor;
    editor.title(_("Signed whole number")).width(16).max_length(11).only_digits(true).text("-12");
    const auto& text = editor.query_string();
    if (editor.confirmed()) {
        int value = 0;
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        if (result.ec != std::errc{} || result.ptr != end) {
            popup(_("Enter a valid whole number."));
        } else {
            popup(_("Confirmed: %d"), value);
        }
    }
}

void multiline_editor() {
    string_editor_window
        editor([] { return new_centered_win(std::min(16, TERMY - 2), std::min(72, TERMX - 2)); },
               sample_paragraphs(16), {.show_line_numbers = true, .title = _("Multiline editor")});
    const auto [confirmed, text] = editor.query_string();
    if (confirmed) { popup(_("Confirmed %d lines."), 1 + std::ranges::count(text, '\n')); }
}

void scrolling_text() {
    catacurses::window frame;
    catacurses::window body;
    scrolling_text_view view(body);
    const auto sample = sample_paragraphs(36);
    input_context context(gallery_context);
    for (const auto* action : {"UP", "DOWN", "PAGE_UP", "PAGE_DOWN", "QUIT"}) {
        context.register_action(action);
    }
    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        frame = new_centered_win(TERMY - 2, std::min(76, TERMX - 2));
        body = catacurses::newwin(
            getmaxy(frame) - 4, getmaxx(frame) - 2, point(getbegx(frame), getbegy(frame) + 1));
        view.set_text(sample);
        adaptor.position_from_window(frame);
    });
    ui.on_redraw([&](const ui_adaptor&) {
        werase(frame);
        menu_style::draw_frame(frame, _("Scrollable text"), BORDER_COLOR, menu_style::text());
        const auto lines = format_action_hints(
            context,
            {{"QUIT", to_translation("Back")},
             {"UP", to_translation("Scroll up")},
             {"DOWN", to_translation("Scroll down")},
             {"PAGE_UP", to_translation("Page up")},
             {"PAGE_DOWN", to_translation("Page down")}},
            getmaxx(frame) - 4);
        draw_action_hints(frame, point(2, getmaxy(frame) - 3), lines, 2);
        wnoutrefresh(frame);
        view.draw(menu_style::text());
    });
    ui.mark_resize();
    while (true) {
        ui_manager::redraw();
        const auto action = context.handle_input();
        if (action == "QUIT") {
            return;
        } else if (action == "UP") {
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

void presentation_primitives() {
    catacurses::window frame;
    input_context context(gallery_context);
    context.register_action("QUIT");
    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        frame = new_centered_win(std::min(20, TERMY - 2), std::min(76, TERMX - 2));
        adaptor.position_from_window(frame);
    });
    ui.on_redraw([&](const ui_adaptor&) {
        werase(frame);
        menu_style::
            draw_frame(frame, _("Presentation primitives"), BORDER_COLOR, menu_style::text());
        mvwprintz(frame, point(2, 2), menu_style::text(), "%s", _("Left: normal"));
        center_print(frame, 2, menu_style::selected(), _("Center: selected"));
        right_print(frame, 2, 2, menu_style::disabled(), _("Right: disabled"));
        mvwprintz(frame, point(2, 4), c_yellow, "%s", _("Warning"));
        mvwprintz(frame, point(2, 5), c_light_red, "%s", _("Error"));
        const auto [bar, color] = get_bar(60, 100, 10);
        mvwprintz(frame, point(2, 7), color, _("Status: %s"), bar);
        fold_and_print(
            frame, point(2, 9), getmaxx(frame) - 4, menu_style::description(),
            _("This paragraph uses the standard wrapping helper. It illustrates how "
              "longer explanatory text breaks across character cells inside the "
              "available width."));
        const auto hints =
            format_action_hints(context, {{"QUIT", to_translation("Back")}}, getmaxx(frame) - 4);
        draw_action_hints(frame, point(2, getmaxy(frame) - 2), hints, 1);
        wnoutrefresh(frame);
    });
    ui.mark_resize();
    do { ui_manager::redraw(); } while (context.handle_input() != "QUIT");
}

void stress_settings() {
    std::string value = _(
        "An intentionally long setting value with wide characters: 全角文字、漢字、かな、カナ");
    settings_list menu({}, gallery_context);
    menu.select(menu.add_row(
        {_("A deliberately long setting label that exceeds the label column"), editable_text(value),
         long_description}));
    auto panel = catacurses::window{};
    menu.run_in_page({
        .header_rows = 1,
        .draw_frame =
            [](const catacurses::window& w) {
                menu_style::
                    draw_frame(w, _("Layout stress: settings"), BORDER_COLOR, menu_style::text());
            },
        .confirm_exit = [] { return true; },
        .on_resize = [&] { panel = catacurses::newwin(5, 22, point(TERMX - 23, 1)); },
        .draw_overlay =
            [&] {
                werase(panel);
                menu_style::draw_frame(panel, _("Preview"), BORDER_COLOR, menu_style::text());
                trim_and_print(panel, point(1, 2), getmaxx(panel) - 2, menu_style::text(), value);
                wnoutrefresh(panel);
            },
        .right_panel_width = 24,
    });
}

void compact_customization() {
    std::string name = _("Alex");
    constexpr int form_width = 44;
    const std::array values{_("Short"), _("Medium"), _("Long")};
    int hair = 1;
    settings_list menu({}, gallery_context);
    menu.add_row({_("Personal information"), settings_list::heading{}});
    menu.add_row({_("Name"), editable_text(name)});
    menu.add_row({{}, settings_list::separator{}});
    menu.add_row({_("Appearance"), settings_list::heading{}});
    menu.add_row(
        {_("Hairstyle"),
         settings_list::enumeration{
             [&] { return values[hair]; },
             [&](int step) {
                 const int count = values.size();
                 hair = (hair + step + count) % count;
             },
             [&] {
                 uilist picker;
                 picker.title = _("Hairstyle");
                 for (const auto& value : values) { picker.addentry(value); }
                 picker.selected = hair;
                 picker.query();
                 if (picker.ret >= 0) { hair = picker.ret; }
             }}});
    auto preview = catacurses::window{};
    menu.run_in_page({
        .header_rows = 1,
        .draw_frame =
            [](const catacurses::window& window) {
                menu_style::draw_frame(window, _("Compact customization"), BORDER_COLOR, c_white);
            },
        .confirm_exit = [] { return true; },
        .on_resize =
            [&] {
                preview = catacurses::newwin(7, 21, point(std::min(form_width, TERMX - 23) + 1, 1));
            },
        .draw_overlay =
            [&] {
                werase(preview);
                menu_style::draw_frame(preview, _("Preview"), BORDER_COLOR, c_white);
                trim_and_print(preview, point(1, 2), 19, c_white, name);
                trim_and_print(preview, point(1, 4), 19, c_light_gray, values[hair]);
                wnoutrefresh(preview);
            },
        .right_panel_width = 23,
        .max_controls_width = form_width,
    });
}

void stress_selection() {
    uilist menu;
    menu.title = _("A deliberately long selection menu title that cannot fit in the sample window");
    menu.w_width_setup = 44;
    menu.desc_enabled = true;
    menu.addentry_desc(_("Wide labels: 全角文字、漢字、かな、カナ、全角文字"), long_description());
    menu.addentry_desc(_("Ordinary sample"), _("A short description for comparison."));
    menu.set_action_hints(
        {{"QUIT", to_translation("Back")},
         {"CONFIRM", to_translation("Select the highlighted sample entry")},
         {"FILTER", to_translation("Filter the sample entries")},
         {"PAGE_UP", to_translation("Move up by one page")},
         {"PAGE_DOWN", to_translation("Move down by one page")},
         {"HELP_KEYBINDINGS", to_translation("Inspect the current keyboard bindings")}});
    show_selection(menu);
}

void empty_selection() {
    uilist menu;
    menu.title = _("Empty selection menu");
    menu.query();
    if (menu.ret == UILIST_ERROR) {
        popup(_("The selection menu returned UILIST_ERROR without opening: it has no entries."));
    } else {
        popup(_("The empty selection menu returned %d."), menu.ret);
    }
}

void embedded_detail_sample() {
    auto menu = detail_list(
        {}, gallery_context,
        {{{0, {}},
          _("No entries."),
          {},
          {},
          {{_("Samples"), {{1, _("Sample"), _("Sample"), long_description()}}},
           {_("Empty group"), {}}}}},
        {});
    menu.run_in_page({
        .header_rows = 2,
        .draw_frame =
            [](const catacurses::window& w) {
                menu_style::
                    draw_frame(w, _("Embedded detail list"), BORDER_COLOR, menu_style::text());
                menu_style::draw_divider(w, 1, BORDER_COLOR);
                trim_and_print(
                    w, point(getmaxx(w) - 24, 3), 22, menu_style::text(), _("Preview area"));
            },
        .confirm_exit = [] { return query_yn(_("Leave this sample?")); },
        .right_panel_width = 24,
    });
}

void unavailable_selection() {
    uilist menu;
    menu.title = _("All entries unavailable");
    menu.filtering = false;
    menu.addentry(0, false, 'a', _("Unavailable action A"));
    menu.addentry(1, false, 'b', _("Unavailable action B"));
    menu.set_action_hints({{"QUIT", to_translation("Back")}});
    show_selection(menu);
}

void layout_stress() {
    browse_demonstrations(
        _("Layout stress"),
        {
            {to_translation("Long labels, values and descriptions"), stress_settings},
            {to_translation("Long title, wide text and wrapped hints"), stress_selection},
            {to_translation("Empty list"), empty_selection},
            {to_translation("All entries unavailable"), unavailable_selection},
            {to_translation("Embedded detail list"), embedded_detail_sample},
        });
}

void grouped_details(detail_list::selection_mode mode) {
    const auto label = _("A long entry with wide characters: 全角文字、漢字");
    std::vector<detail_list::section> sections{
        {_("Travel"),
         {{0, label, label, sample_paragraphs(18)},
          {1, _("Canteen"), _("Canteen"), long_description()},
          {2, _("Unavailable"), _("Unavailable"), _("This entry cannot be selected."), true}}},
        {_("Empty group"), {}},
        {_("Tools and equipment for emergency repairs"), {}}};
    for (int i = 3; i < 53; ++i) {
        const auto name = string_format(_("Sample entry %02d"), i + 1);
        sections.back().entries.push_back({i, name, name, long_description()});
    }
    std::vector<int> committed;
    if (mode != detail_list::selection_mode::browse) { committed.push_back(1); }
    if (mode == detail_list::selection_mode::multiple) { committed.push_back(8); }
    std::string filter;
    std::vector<detail_list::page> pages{{{0, _("Samples")}, _("No samples available."), {}}};
    if (mode == detail_list::selection_mode::browse) {
        pages.push_back({{1, _("History")}, _("There is no history yet."), {}});
    }
    detail_list
        menu(_("Grouped detail browser"), gallery_context, std::move(pages),
             {.list_percent = 40, .indicators = mode});
    const auto rebuild = [&] {
        auto visible = sections;
        for (auto& group : visible) {
            std::erase_if(group.entries, [&](const auto& entry) {
                return !lcmatch(entry.label, filter);
            });
            for (auto& entry : group.entries) {
                entry.committed = std::ranges::contains(committed, entry.id);
            }
        }
        menu.set_sections(0, std::move(visible), !filter.empty());
        std::string summary =
            mode == detail_list::selection_mode::browse
                ? std::string{}
                : string_format(_("%d selected"), static_cast<int>(committed.size()));
        if (!filter.empty()) { summary += "  " + string_format(_("Filter: %s"), filter); }
        menu.set_summary(summary);
    };
    rebuild();
    menu.add_action(
        {"FILTER", to_translation("Search"),
         [&](auto) {
             string_input_popup input;
             input.title(_("Search")).width(50);
             input.edit(filter);
             if (!input.canceled()) { rebuild(); }
             return false;
         },
         [&](auto) { return menu.active_tab() == 0; }});
    if (mode != detail_list::selection_mode::browse) {
        menu.add_action(
            {"CONFIRM", to_translation("Select"),
             [&](auto id) {
                 if (mode == detail_list::selection_mode::single) {
                     committed = {*id};
                 } else if (std::erase(committed, *id) == 0) {
                     committed.push_back(*id);
                 }
                 rebuild();
                 return false;
             },
             [](auto id) { return id && *id != 2; }});
        menu.run();
    } else {
        bool show_summary = false;
        menu.add_action(
            {"CONFIRM", to_translation("Toggle summary"), [&](auto) {
                 show_summary = !show_summary;
                 menu.set_summary(show_summary ? long_description() : std::string{});
                 return false;
             }});
        menu.run_in_page({
            .header_rows = 1,
            .draw_frame =
                [](const catacurses::window& window) {
                    menu_style::
                        draw_frame(window, _("Grouped detail browser"), BORDER_COLOR, c_white);
                },
            .confirm_exit = [] { return true; },
        });
    }
}

void browse_detail_samples() { grouped_details(detail_list::selection_mode::browse); }

void single_selection_details() { grouped_details(detail_list::selection_mode::single); }

void multi_selection_details() { grouped_details(detail_list::selection_mode::multiple); }

void grouped_settings_details() {
    settings_list menu({}, gallery_context, {.detail_pane = true, .controls_percent = 45});
    bool enabled = true;
    int pace = 0;
    const std::array values{_("Normal"), _("Fast"), _("Slow")};
    menu.add_row({_("Movement"), settings_list::heading{}});
    menu.add_row(
        {_("Pace"),
         settings_list::enumeration{
             [&] { return values[pace]; }, [&](int step) { pace = (pace + step + 3) % 3; }},
         [&] { return std::string(values[pace]) + "\n\n" + sample_paragraphs(18); }});
    menu.add_row({_("Safety"), settings_list::heading{}});
    menu.add_row(
        {_("Warn before entering danger"),
         settings_list::boolean{[&] { return enabled; }, [&](bool value) { enabled = value; }},
         [] { return _("Warns before entering hazardous terrain."); }});
    for (int i = 1; i <= 48; ++i) {
        menu.add_row(
            {string_format(_("Unavailable setting %d"), i),
             settings_list::boolean{[] { return false; }, [](bool) {}},
             long_description,
             [] { return false; },
             {},
             true});
    }
    menu.run_in_page({
        .header_rows = 1,
        .draw_frame =
            [](const catacurses::window& window) {
                menu_style::
                    draw_frame(window, _("Grouped settings with details"), BORDER_COLOR, c_white);
            },
        .confirm_exit = [] { return true; },
    });
}

void review_details() {
    sectioned_summary::run({
        .context = gallery_context,
        .title = _("Alex"),
        .subtitle = _("Mechanic · Sample review"),
        .sections =
            {
                {_("Starting circumstances"), _("Evacuee\nShelter")},
                {_("Skills"), _("Mechanics: 5\nElectronics: 3"), true},
                {_("Backgrounds"), _("Outdoor Enthusiast\nAmateur Mechanic")},
                {_("Equipment"), sample_paragraphs(12), true},
                {_("Notes"), sample_paragraphs(6)},
                {_("Empty section"), {}},
            },
        .actions = {{{"CONFIRM", to_translation("Accept")}, [] { return true; }}},
    });
}

void inspection_summary() {
    sectioned_summary::page page{
        .context = gallery_context,
        .title = _("Alex, Mechanic"),
        .sections =
            {
                {_("Relationship"), _("Trust: Trusting\nFear: Wary\nRegard: Values your presence"),
                 true},
                {_("Estimated attributes"),
                 _("Strength: 8 - 10\nDexterity: Unknown\nIntelligence: Unknown\nPerception: Unknown")},
                {_("Equipment"), _("Wielding: Wrench\nWearing:\n  Work jacket\n  Boots")},
                {_("Condition"), _("Not tired")},
            },
        .compact = true,
    };
#if defined(TILES)
    npc sample;
    sample.male = false;
    if (character_preview_window::existing_available()) {
        page.draw_preview = [&](const menu_style::menu_region& bounds) {
            character_preview_window::display_existing(sample, bounds);
        };
    }
#endif
    sectioned_summary::run(page);
}

void hierarchical_catalogue() {
    struct sample {
        const char* id;
        std::string label;
        bool available;
    };
    const std::array entries{
        sample{"hammer", _("Hammer"), true},
        sample{"saw", _("Folding saw with a replaceable fine-tooth blade"), true},
        sample{"rope", _("Rope"), false},
        sample{"lamp", _("Camping lantern"), true},
    };
    static catalogue::browsing_state browsing;
    catalogue::tree tree;
    std::string query;
    std::set<std::string> collapsed;
    const auto rebuild = [&](const std::string& focus) {
        tree.clear();
        const int gear = tree.add_group("gear", _("Equipment"));
        const int tools = tree.add_group("tools", _("Hand tools"), gear);
        tree.add_group("empty", _("Empty group"), gear);
        const int supplies = tree.add_group("supplies", _("Supplies"));
        for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
            if (query.empty() || lcmatch(entries[i].label, query)) {
                tree.add_entry(entries[i].id, i, i < 2 ? tools : supplies);
            }
        }
        if (query.empty()) { tree.open_initial(browsing); }
        tree.refresh(
            focus.empty() && query.empty() ? browsing.focus : focus,
            [&](const auto& node) {
                return query.empty()
                         ? browsing.expanded.contains(node.id)
                         : !collapsed.contains(node.id);
            },
            [&](int entry) { return entries[entry].id; });
    };
    rebuild(browsing.focus);

    input_context context(gallery_context);
    context.register_updown();
    context.register_leftright();
    for (const auto* action :
         {"PAGE_UP", "PAGE_DOWN", "HOME", "END", "FILTER", "RESET_FILTER", "TEXT_SCROLL_UP",
          "TEXT_SCROLL_DOWN", "CONFIRM", "QUIT", "HELP_KEYBINDINGS"}) {
        context.register_action(action);
    }
    catacurses::window window;
    int rows = 0;
    int offset = 0;
    int details_offset = 0;
    std::vector<std::string> details;
    std::optional<menu_style::menu_layout> layout;
    const auto hints_for = [&](bool measuring) {
        std::vector<action_hint> hints;
        const auto* focused = tree.focused();
        if (measuring || (focused && focused->group)) {
            hints.push_back(
                {"CONFIRM",
                 measuring || focused->expanded
                     ? to_translation("Collapse")
                     : to_translation("Expand")});
        } else if (focused && entries[focused->entry].available) {
            hints.push_back({"CONFIRM", to_translation("Select")});
        }
        hints.push_back({"FILTER", to_translation("Search")});
        if (measuring || !query.empty()) {
            hints.push_back({"RESET_FILTER", to_translation("Clear")});
        }
        hints.push_back({"TEXT_SCROLL_UP", to_translation("Details up")});
        hints.push_back({"TEXT_SCROLL_DOWN", to_translation("Details down")});
        hints.push_back({"QUIT", to_translation("Back")});
        return hints;
    };
    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& ui) {
        const int width = std::min(100, TERMX);
        const int height = std::min(22, TERMY);
        const int hints =
            format_action_hints(context, hints_for(true), menu_style::menu_text_width(width))
                .size();
        layout = menu_style::calculate_menu_layout(
            {.width = width,
             .height = height,
             .pane_headings = true,
             .footer_rows = hints,
             .panes = {{40, 8}, {60, 12}}});
        rows = layout ? layout->panes[0].content.height : 0;
        window =
            catacurses::newwin(height, width, point((TERMX - width) / 2, (TERMY - height) / 2));
        ui.position_from_window(window);
    });
    ui.on_redraw([&](ui_adaptor& ui) {
        if (!layout) { return menu_style::draw_unavailable(window); }
        werase(window);
        menu_style::draw_menu(window, *layout, _("Hierarchical catalogue"));
        const auto* focused = tree.focused();
        const auto& list_pane = layout->panes[0];
        const auto& list = list_pane.content;
        const auto& details_pane = layout->panes[1];
        const int details_width = details_pane.content.width;
        menu_style::draw_heading(window, list_pane, _("Entries"));
        menu_style::draw_heading(window, details_pane, _("Details"));
        tree.scroll_to_focus(offset, rows);
        for (int i = offset; i < std::min(tree.rows(), offset + rows); ++i) {
            const auto& node = tree.at(i);
            const point from(list.x, list.y + i - offset);
            const auto color = node.group || entries[node.entry].available ? c_white : c_light_gray;
            if (i == tree.selected()) { ui.set_cursor(window, from); }
            trim_and_print(
                window, from, list.width, i == tree.selected() ? hilite(color) : color,
                node.group ? node.heading(list.width) : node.prefix() + entries[node.entry].label);
        }
        text_viewport::draw_overflow(window, list_pane.scrollbar, tree.rows(), offset);
        if (focused && focused->group) {
            details = foldstring(focused->label, details_width);
        } else if (focused) {
            const auto& entry = entries[focused->entry];
            details = foldstring(
                entry.label + "\n\n" + (entry.available ? _("Available") : _("Unavailable"))
                    + "\n\n" + sample_paragraphs(12),
                details_width);
        } else {
            details = foldstring(_("No entries match."), details_width);
        }
        text_viewport::scroll(details_offset, 0, details.size(), rows);
        text_viewport::draw(window, details_pane, details, details_offset, c_light_gray);
        const auto& footer = layout->footer;
        draw_action_hints(
            window, menu_style::origin(footer),
            format_action_hints(context, hints_for(false), footer.width), footer.height);
        wnoutrefresh(window);
    });
    ui.mark_resize();

    while (true) {
        ui_manager::redraw();
        const auto action = context.handle_input();
        const auto previous = tree.focus_id();
        if (action == "QUIT") { return; }
        if (action == "HELP_KEYBINDINGS") { ui.mark_resize(); }
        if (!layout) { continue; }
        bool changed_expansion = false;
        if (tree.navigate(action, rows, [&](const auto& node) {
                auto& changes = query.empty() ? browsing.expanded : collapsed;
                if (!changes.erase(node.id)) { changes.insert(node.id); }
                changed_expansion = true;
            })) {
            if (changed_expansion) { rebuild(previous); }
        } else if (action == "FILTER" || action == "RESET_FILTER") {
            if (action == "FILTER") {
                string_input_popup().title(_("Search:")).width(40).edit(query);
                query = trim(query);
            } else {
                query.clear();
            }
            collapsed.clear();
            rebuild(query.empty() ? browsing.focus : previous);
        } else if (action == "TEXT_SCROLL_UP" || action == "TEXT_SCROLL_DOWN") {
            text_viewport::scroll(
                details_offset, action == "TEXT_SCROLL_UP" ? -rows : rows, details.size(), rows);
        } else if (action == "CONFIRM") {
            const auto* focused = tree.focused();
            if (focused && entries[focused->entry].available) {
                popup(_("Selected: %s"), entries[focused->entry].label);
            }
        }
        const auto current = tree.focus_id();
        if (current != previous) { details_offset = 0; }
        if (query.empty() && !current.empty()) { browsing.focus = current; }
    }
}

void shared_menu_layout() {
    input_context context(gallery_context);
    const std::vector<action_hint> hints{
        {"LEFT", to_translation("Fewer panes")},
        {"RIGHT", to_translation("More panes")},
        {"UP", to_translation("Toggle contextual summary")},
        {"DOWN", to_translation("Toggle border headings")},
        {"CONFIRM", to_translation("Toggle primary tabs")},
        {"NEXT_TAB", to_translation("Next tab")},
        {"PREV_TAB", to_translation("Previous tab")},
        {"PAGE_UP", to_translation("Toggle full height")},
        {"PAGE_DOWN", to_translation("Toggle narrow layout")},
        {"FILTER", to_translation("Toggle action hints")},
        {"QUIT", to_translation("Back")}};
    for (const auto& hint : hints) { context.register_action(hint.action, hint.label); }

    int pane_count = 2;
    bool summary = true;
    bool headings = true;
    bool show_tabs = false;
    tab_navigation tabs(
        {{0, _("Overview")},
         {1, _("Details")},
         {2, _("History")},
         {3, _("Notes")},
         {4, _("Long translated labels: 全角文字、漢字")},
         {5, _("Records")},
         {6, _("Results")}});
    bool full_height = false;
    bool narrow = false;
    bool footer = true;
    std::optional<menu_style::menu_layout> layout;
    std::vector<std::string> formatted;
    catacurses::window window;
    catacurses::window item_window;
    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& ui) {
        const int width = std::min(narrow ? 44 : 100, TERMX);
        formatted = format_action_hints(context, hints, menu_style::menu_text_width(width));
        const bool headings_on_frame = headings && !summary && !show_tabs;
        menu_style::menu_layout_spec spec{
            .width = width,
            .height = TERMY,
            .primary_tabs = show_tabs,
            .summary_rows = summary ? 1 : 0,
            .pane_headings = headings && !headings_on_frame,
            .pane_headings_on_frame = headings_on_frame,
            .footer_rows = footer ? static_cast<int>(formatted.size()) : 0,
            .max_content_rows = full_height ? 0 : 9};
        spec.panes.resize(pane_count, {1, 8});
        spec.panes[0].min_width = 8;
        layout = menu_style::calculate_menu_layout(spec);
        const int height = layout ? layout->height : TERMY;
        const point origin((TERMX - width) / 2, (TERMY - height) / 2);
        window = catacurses::newwin(height, width, origin);
        item_window = {};
        if (layout && layout->panes.size() == 3) {
            const auto& pane = layout->panes.back().interior;
            item_window =
                catacurses::newwin(pane.height, pane.width, origin + menu_style::origin(pane));
        }
        ui.position_from_window(window);
    });
    ui.on_redraw([&](const ui_adaptor&) {
        if (!layout) { return menu_style::draw_unavailable(window); }
        werase(window);
        menu_style::draw_menu(window, *layout, _("Shared menu layout"));
        menu_style::draw_menu_tabs(window, *layout, tabs);
        if (summary) {
            trim_and_print(window, menu_style::origin(layout->summary), layout->summary.width,
                           c_light_gray, _("Resize or toggle regions to compare layouts."));
        }
        const std::array<std::string, 3> labels{_("Entries"), _("Details"), _("Result")};
        for (std::size_t i = 0; i < layout->panes.size(); ++i) {
            const auto& pane = layout->panes[i];
            menu_style::draw_heading(window, pane, labels[i]);
            if (i == 2) { continue; }
            const auto lines = foldstring(sample_paragraphs(4), pane.content.width);
            text_viewport::draw(window, pane, lines, 0, c_light_gray);
        }
        draw_action_hints(
            window, menu_style::origin(layout->footer), formatted, layout->footer.height);
        wnoutrefresh(window);
        if (item_window) {
            item_info_data data(_("Sample item"), "", {}, {});
            data.without_getch = true;
            data.without_border = true;
            data.use_full_win = true;
            data.scrollbar_left = false;
            draw_item_info(item_window, data);
        }
    });
    ui.mark_resize();
    while (true) {
        ui_manager::redraw();
        const auto action = context.handle_input();
        if (action == "QUIT") { return; }
        if (action == "LEFT") { pane_count = std::max(1, pane_count - 1); }
        if (action == "RIGHT") { pane_count = std::min(3, pane_count + 1); }
        if (action == "UP") { summary = !summary; }
        if (action == "DOWN") { headings = !headings; }
        if (action == "CONFIRM") { show_tabs = !show_tabs; }
        if (show_tabs && (action == "NEXT_TAB" || action == "PREV_TAB")) {
            tabs.cycle(action == "NEXT_TAB");
        }
        if (action == "PAGE_UP") { full_height = !full_height; }
        if (action == "PAGE_DOWN") { narrow = !narrow; }
        if (action == "FILTER") { footer = !footer; }
        ui.mark_resize();
    }
}
} // namespace

void show_ui_component_gallery() {
    browse_demonstrations(
        _("UI Component Gallery"),
        {
            {to_translation("Basic selection menu"), basic_selection},
            {to_translation("Long selection menu"), long_selection},
            {to_translation("Searchable selection menu"), searchable_selection},
            {to_translation("Categorized selection menu"), categorized_selection},
            {to_translation("Selection menu with secondary columns"), secondary_columns},
            {to_translation("All settings controls"), all_settings},
            {to_translation("Grouped settings"), grouped_settings},
            {to_translation("Disabled and dependent settings"), disabled_settings},
            {to_translation("Numeric settings"), numeric_settings},
            {to_translation("Long settings list"), long_settings},
            {to_translation("Tabbed settings"), tabbed_settings},
            {to_translation("Modal dialogs"), modal_dialogs},
            {to_translation("Single-line editor"), single_line_editor},
            {to_translation("Numeric editor"), numeric_editor},
            {to_translation("Multiline editor"), multiline_editor},
            {to_translation("Editor with a long prompt"), long_text_prompt},
            {to_translation("Scrollable text"), scrolling_text},
            {to_translation("Presentation primitives"), presentation_primitives},
            {to_translation("Shared menu layout"), shared_menu_layout},
            {to_translation("Layout stress"), layout_stress},
            {to_translation("Long searchable grouped browser"), browse_detail_samples},
            {to_translation("Hierarchical catalogue"), hierarchical_catalogue},
            {to_translation("Grouped single selection"), single_selection_details},
            {to_translation("Grouped multi-selection"), multi_selection_details},
            {to_translation("Grouped settings with details"), grouped_settings_details},
            {to_translation("Compact customization with picker"), compact_customization},
            {to_translation("Read-only review"), review_details},
            {to_translation("Read-only character inspection"), inspection_summary},
        });
}
