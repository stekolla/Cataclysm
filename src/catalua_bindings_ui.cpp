#include "catacharset.h"
#include "catalua_bindings.h"
#include "catalua_bindings_utils.h"
#include "catalua_luna.h"
#include "catalua_luna_doc.h"
#include "debug.h"
#include "lua_sidebar_widgets.h"
#include "panels.h"
#include "popup.h"
#include "string_input_popup.h"
#include "ui.h"
#include "ui/detail_list.h"
#include "ui/settings_list.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace {
constexpr auto lua_menu_context = "LUA_STANDARD_MENU";
constexpr auto apply_action = "LUA_MENU_APPLY";

[[noreturn]] void invalid_menu(const std::string& message) {
    throw std::invalid_argument("Lua menu: " + message);
}

template <typename T>
auto read_field(const sol::table& table, const char* key, std::optional<T> fallback = {}) -> T {
    const auto value = table.raw_get<sol::object>(key);
    if (value == sol::lua_nil && fallback) { return *fallback; }
    if constexpr (std::is_same_v<T, int>) {
        if (value.get_type() == sol::type::number) {
            const double number = value.as<double>();
            if (std::trunc(number) == number && number >= std::numeric_limits<int>::min()
                && number <= std::numeric_limits<int>::max()) {
                return static_cast<int>(number);
            }
        }
    } else if (value.get_type() == sol::lua_type_of_v<T>) {
        return value.as<T>();
    }
    invalid_menu(std::string("invalid or missing field '") + key + "'");
}

template <typename T>
auto read_array(const sol::table& table, const char* key, bool optional = false) -> std::vector<T> {
    const auto field = table.raw_get<sol::object>(key);
    if (optional && field == sol::lua_nil) { return {}; }
    if (!field.is<sol::table>()) { invalid_menu(std::string("expected array '") + key + "'"); }
    const auto array = field.as<sol::table>();
    const auto size = array.size();
    std::size_t count = 0;
    for (const auto& pair : array) {
        if (pair.first.get_type() != sol::type::number
            || pair.second.get_type() != sol::lua_type_of_v<T>) {
            invalid_menu(std::string("invalid array '") + key + "'");
        }
        const auto index = pair.first.as<double>();
        if (index < 1 || std::trunc(index) != index || index > static_cast<double>(size)) {
            invalid_menu(std::string("invalid array index in '") + key + "'");
        }
        ++count;
    }
    if (count != size) { invalid_menu(std::string("sparse array '") + key + "'"); }
    std::vector<T> items;
    items.reserve(count);
    for (std::size_t i = 1; i <= count; ++i) { items.push_back(array.raw_get<T>(i)); }
    return items;
}

auto require_id(const sol::table& table, std::set<std::string>& used) -> std::string {
    auto id = read_field<std::string>(table, "id");
    if (id.empty() || !used.insert(id).second) {
        invalid_menu("empty or duplicate ID '" + id + "'");
    }
    return id;
}

auto shortcut_action(int slot, std::set<int>& used) -> std::string {
    if (slot < 1 || slot > 3 || !used.insert(slot).second) {
        invalid_menu("shortcut must be a unique slot from 1 to 3");
    }
    return "LUA_MENU_ACTION_" + std::to_string(slot);
}

auto literal_label(const std::string& text) -> translation { return no_translation(text); }

void require_interactive_menu() {
    if (test_mode) { invalid_menu("interactive menus are unavailable in test mode"); }
}

using draft_value = std::variant<bool, int, double, std::string>;

auto decimal_control(double& value, double minimum, double maximum, double step)
    -> settings_list::numeric_editor {
    const auto edit_value = [&value]() {
        std::ostringstream output;
        output.imbue(std::locale::classic());
        output.precision(std::numeric_limits<double>::max_digits10);
        output << value;
        return output.str();
    };
    return {
        [&value] { return string_format("%.12g", value); },
        [&value, minimum, maximum, step](int direction) {
            value = std::clamp(value + direction * step, minimum, maximum);
        },
        edit_value,
        [&value, minimum, maximum](const std::string& text) -> std::optional<std::string> {
            std::istringstream input(text);
            input.imbue(std::locale::classic());
            double next = 0;
            if (!(input >> std::noskipws >> next) || !input.eof() || !std::isfinite(next)) {
                return _("Enter a decimal number using a period.");
            }
            if (next < minimum || next > maximum) {
                return string_format(_("Enter a value from %1$.12g to %2$.12g."), minimum, maximum);
            }
            value = next;
            return std::nullopt;
        }};
}

auto settings_control(
    const sol::table& row, const std::string& type, std::map<std::string, draft_value>& drafts,
    const std::string& id) -> settings_list::control {
    if (type == "boolean") {
        auto& value = std::get<bool>(
            drafts.emplace(id, read_field<bool>(row, "value")).first->second);
        return settings_list::
            boolean{[&value] { return value; }, [&value](bool next) { value = next; }};
    }
    if (type == "number") {
        const int minimum = read_field<int>(row, "min");
        const int maximum = read_field<int>(row, "max");
        const int step = read_field<int>(row, "step", 1);
        const int initial = read_field<int>(row, "value");
        if (initial < minimum || initial > maximum || step <= 0) {
            invalid_menu("invalid numeric bounds, step, or value for '" + id + "'");
        }
        auto& value = std::get<int>(drafts.emplace(id, initial).first->second);
        return settings_list::numeric{
            [&value] { return value; }, [&value](int next) { value = next; }, minimum, maximum,
            step};
    }
    if (type == "decimal") {
        const double minimum = read_field<double>(row, "min");
        const double maximum = read_field<double>(row, "max");
        const double step = read_field<double>(row, "step");
        const double initial = read_field<double>(row, "value");
        if (!std::isfinite(minimum) || !std::isfinite(maximum) || !std::isfinite(step)
            || !std::isfinite(initial) || initial < minimum || initial > maximum || step <= 0) {
            invalid_menu("invalid decimal bounds, step, or value for '" + id + "'");
        }
        auto& value = std::get<double>(drafts.emplace(id, initial).first->second);
        return decimal_control(value, minimum, maximum, step);
    }
    if (type == "enum") {
        auto choices = read_array<std::string>(row, "values");
        const auto initial = read_field<std::string>(row, "value");
        const std::set<std::string> unique(choices.begin(), choices.end());
        if (!unique.contains(initial) || unique.size() != choices.size()) {
            invalid_menu("missing initial choice or duplicate choices for '" + id + "'");
        }
        auto& value = std::get<std::string>(drafts.emplace(id, initial).first->second);
        return settings_list::enumeration{
            [&value] { return value; },
            [&value, choices = std::move(choices)](int direction) {
                const auto index = std::ranges::find(choices, value) - choices.begin();
                const auto size = static_cast<std::ptrdiff_t>(choices.size());
                value = choices[(index + direction + size) % size];
            }};
    }
    if (type == "text") {
        const int limit = read_field<int>(row, "max_length", 256);
        const auto initial = read_field<std::string>(row, "value");
        if (limit <= 0 || utf8_wrapper(initial).length() > static_cast<std::size_t>(limit)) {
            invalid_menu("invalid text length for '" + id + "'");
        }
        auto& value = std::get<std::string>(drafts.emplace(id, initial).first->second);
        return settings_list::text{
            [&value] { return value; }, [&value](const std::string& next) { value = next; }, limit};
    }
    if (type == "read_only") {
        return settings_list::read_only{[value = read_field<std::string>(row, "value")] {
            return value;
        }};
    }
    if (type == "category") {
        return settings_list::category{read_field<bool>(row, "expanded", false)};
    }
    invalid_menu("unknown control type '" + type + "'");
}

auto lua_settings(const sol::table& config, sol::this_state state) -> sol::table {
    std::map<std::string, draft_value> drafts;
    std::set<std::string> ids;
    std::set<std::string> page_ids;
    std::set<std::string> dependencies;
    std::set<int> shortcuts;
    std::optional<std::string> action;
    settings_list menu(read_field<std::string>(config, "title"), lua_menu_context);
    const auto pages = read_array<sol::table>(config, "pages", true);
    const bool has_pages = config.raw_get<sol::object>("pages") != sol::lua_nil;
    if (has_pages && (pages.empty() || config.raw_get<sol::object>("rows") != sol::lua_nil)) {
        invalid_menu("specify rows or a nonempty pages array, not both");
    }
    const auto add_rows = [&](const sol::table& page, int page_id) {
        std::map<std::string, int> categories;
        for (const auto& definition : read_array<sol::table>(page, "rows")) {
            const auto id = require_id(definition, ids);
            const auto type = read_field<std::string>(definition, "type");
            const auto label = read_field<std::string>(definition, "label");
            const auto description = read_field<std::string>(definition, "description", "");
            const auto parent = read_field<std::string>(definition, "parent", "");
            const auto dependency = read_field<std::string>(definition, "enabled_if", "");
            const bool enabled = read_field<bool>(definition, "enabled", true);
            std::optional<int> parent_id;
            if (!parent.empty()) {
                const auto found = categories.find(parent);
                if (found == categories.end() || type == "category") {
                    invalid_menu("parent must be an earlier category on the same page");
                }
                parent_id = found->second;
            }
            if (!dependency.empty()) { dependencies.insert(dependency); }
            settings_list::control control;
            if (type == "action") {
                control = settings_list::action{[&, id] {
                    action = id;
                    menu.accept();
                }};
            } else {
                control = settings_control(definition, type, drafts, id);
            }
            auto row = settings_list::row{
                .label = label,
                .value = std::move(control),
                .enabled =
                    [&, enabled, dependency] {
                        return enabled
                            && (dependency.empty() || std::get<bool>(drafts.at(dependency)));
                    },
                .inspect_when_disabled = true,
                .parent = parent_id};
            if (!description.empty()) {
                row.description = [description] { return description; };
            }
            const int row_id = menu.add_row(page_id, std::move(row));
            if (type == "category") { categories.emplace(id, row_id); }
            if (definition.raw_get<sol::object>("shortcut") != sol::lua_nil) {
                if (type == "read_only") { invalid_menu("read-only rows cannot have shortcuts"); }
                menu.bind_row(
                    {shortcut_action(read_field<int>(definition, "shortcut"), shortcuts),
                     literal_label(label)},
                    row_id);
            }
        }
    };
    if (pages.empty()) {
        add_rows(config, 0);
    } else {
        for (const auto& page : pages) {
            require_id(page, page_ids);
            add_rows(page, menu.add_page(read_field<std::string>(page, "label")));
        }
    }
    for (const auto& dependency : dependencies) {
        const auto found = drafts.find(dependency);
        if (found == drafts.end() || !std::holds_alternative<bool>(found->second)) {
            invalid_menu("enabled_if must name a boolean row: '" + dependency + "'");
        }
    }
    menu.add_shortcut({apply_action, to_translation("Apply")}, [&] { menu.accept(); });
    require_interactive_menu();
    const bool accepted = menu.run();
    sol::state_view lua(state);
    auto result = lua.create_table();
    result["outcome"] = !accepted ? "canceled" : action ? "action" : "accepted";
    if (accepted && action) {
        result["action"] = *action;
    } else if (accepted) {
        auto values = lua.create_table();
        for (const auto& [id, value] : drafts) {
            std::visit([&](const auto& item) { values[id] = item; }, value);
        }
        result["values"] = values;
    }
    return result;
}

auto lua_detail_list(const sol::table& config, sol::this_state state) -> sol::table {
    struct command {
        std::string id;
        std::string input;
        translation label;
    };
    struct selection {
        std::string id;
        std::string tab;
        std::set<std::string> actions;
    };
    std::vector<command> commands;
    std::set<std::string> action_ids;
    std::set<int> shortcuts;
    bool has_confirm = false;
    for (const auto& definition : read_array<sol::table>(config, "actions", true)) {
        const auto id = require_id(definition, action_ids);
        const auto label = literal_label(read_field<std::string>(definition, "label"));
        if (definition.raw_get<sol::object>("shortcut") != sol::lua_nil) {
            commands.push_back(
                {id, shortcut_action(read_field<int>(definition, "shortcut"), shortcuts), label});
        } else {
            if (has_confirm) { invalid_menu("only one detail action can use Enter"); }
            commands.push_back({id, "CONFIRM", label});
            has_confirm = true;
        }
    }

    std::vector<detail_list::page> pages;
    std::vector<selection> selections;
    std::set<std::string> tab_ids;
    std::set<std::string> entry_ids;
    const auto add_page = [&](const sol::table& tab, const std::string& id, std::string label) {
        auto page = detail_list::page{
            {static_cast<int>(pages.size()), std::move(label)},
            read_field<std::string>(tab, "empty_text", ""),
            {}};
        for (const auto& entry : read_array<sol::table>(tab, "entries")) {
            const auto entry_id = require_id(entry, entry_ids);
            const auto name = read_field<std::string>(entry, "label");
            const bool enabled = read_field<bool>(entry, "enabled", true);
            std::set<std::string> available;
            for (const auto& action : read_array<std::string>(entry, "actions", true)) {
                if (!action_ids.contains(action) || !available.insert(action).second) {
                    invalid_menu("unknown or duplicate detail action '" + action + "'");
                }
            }
            page.entries.push_back(
                {.id = static_cast<int>(selections.size()),
                 .label = name,
                 .detail_title = read_field<std::string>(entry, "detail_title", name),
                 .details = read_field<std::string>(entry, "details", ""),
                 .muted = !enabled});
            if (!enabled) { available.clear(); }
            selections.push_back({entry_id, id, std::move(available)});
        }
        pages.push_back(std::move(page));
    };
    const auto tabs = read_array<sol::table>(config, "tabs", true);
    if (config.raw_get<sol::object>("tabs") == sol::lua_nil) {
        add_page(config, "", "");
    } else {
        if (tabs.empty() || config.raw_get<sol::object>("entries") != sol::lua_nil) {
            invalid_menu("specify entries or a nonempty tabs array, not both");
        }
        for (const auto& tab : tabs) {
            const auto id = require_id(tab, tab_ids);
            add_page(tab, id, read_field<std::string>(tab, "label"));
        }
    }
    detail_list
        menu(read_field<std::string>(config, "title"), lua_menu_context, std::move(pages), {});
    menu.set_summary(read_field<std::string>(config, "summary", ""));
    for (const auto& command : commands) {
        menu.add_action(
            {command.input, command.label, [](std::optional<int>) { return true; },
             [&, id = command.id](std::optional<int> entry) {
                 return entry && selections[*entry].actions.contains(id);
             }});
    }
    require_interactive_menu();
    const auto choice = menu.run();
    sol::state_view lua(state);
    auto result = lua.create_table();
    if (choice.action == "QUIT") {
        result["outcome"] = "canceled";
    } else {
        const auto found = std::ranges::find(commands, choice.action, &command::input);
        if (found == commands.end() || !choice.entry_id) {
            invalid_menu("unexpected detail result");
        }
        const auto& entry = selections[*choice.entry_id];
        result["outcome"] = "action";
        result["action"] = found->id;
        result["entry"] = entry.id;
        if (!entry.tab.empty()) { result["tab"] = entry.tab; }
    }
    return result;
}
} // namespace

void cata::detail::reg_ui_elements(sol::state& lua) {
    {
        auto lib = luna::begin_lib(lua, "standard_ui");
        DOC("Open a settings list from a declaration. Returns an outcome and, on Apply, the edited values.");
        luna::set_fx(lib, "settings", &lua_settings);
        DOC("Open a detail list from a declaration. Returns the requested action and entry ID, or cancellation.");
        luna::set_fx(lib, "detail_list", &lua_detail_list);
        luna::finalize_lib(lib);
    }
    {
        sol::usertype<uilist> ut =
            luna::new_usertype<uilist>(lua, luna::no_bases, luna::constructors<uilist()>());
        DOC("Sets title which is on the top line.");
        luna::set_fx(ut, "title", [](uilist& ui, const std::string& text) { ui.title = text; });
        DOC("Sets text which is in upper box.");
        luna::set_fx(ut, "text", [](uilist& ui, const std::string& input) { ui.text = input; });
        DOC("Sets footer text which is in lower box. It overwrites descs of entries unless is empty.");
        luna::set_fx(ut, "footer", [](uilist& ui, const std::string& text) {
            ui.footer_text = text;
        });
        DOC("Puts a lower box. Footer or entry desc appears on it.");
        luna::set_fx(ut, "desc_enabled", [](uilist& ui, bool value) { ui.desc_enabled = value; });
        DOC("Adds an entry. `string` is its name, and `int` is what it returns. If `int` is `-1`, the number is decided orderly.");
        luna::set_fx(ut, "add", [](uilist& ui, int retval, const std::string& text) {
            ui.addentry(retval, true, MENU_AUTOASSIGN, text);
        });
        DOC("Adds an entry with desc(second `string`). `desc_enabled(true)` is required for showing desc.");
        luna::set_fx(
            ut, "add_w_desc",
            [](uilist& ui, int retval, const std::string& text, const std::string& desc) {
                ui.addentry_desc(retval, true, MENU_AUTOASSIGN, text, desc);
            });
        DOC("Adds an entry with desc and col(third `string`). col is additional text on the right of the entry name.");
        luna::set_fx(
            ut, "add_w_col",
            [](uilist& ui, int retval, const std::string& text, const std::string& desc,
               const std::string col) {
                ui.addentry_col(retval, true, MENU_AUTOASSIGN, text, col, desc);
            });
        DOC("Entries from uilist. Remember, in lua, the first element of vector is `entries[1]`, not `entries[0]`.");
        luna::set(ut, "entries", &uilist::entries);
        DOC("Overrides the shared menu border color.");
        luna::set_fx(ut, "border_color", [](uilist& ui, color_id col) {
            ui.border_color = get_all_colors().get(col);
        });
        DOC("Overrides the shared menu text color.");
        luna::set_fx(ut, "text_color", [](uilist& ui, color_id col) {
            ui.text_color = get_all_colors().get(col);
        });
        DOC("Overrides the shared menu title color.");
        luna::set_fx(ut, "title_color", [](uilist& ui, color_id col) {
            ui.title_color = get_all_colors().get(col);
        });
        DOC("Overrides the shared selected-row color.");
        luna::set_fx(ut, "hilight_color", [](uilist& ui, color_id col) {
            ui.hilight_color = get_all_colors().get(col);
        });
        DOC("Overrides the shared menu hotkey color.");
        luna::set_fx(ut, "hotkey_color", [](uilist& ui, color_id col) {
            ui.hotkey_color = get_all_colors().get(col);
        });
        DOC("Returns retval for selected entry, or a negative number on fail/cancel");
        luna::set_fx(ut, "query", [](uilist& ui) {
            ui.query();
            return ui.ret;
        });
    }
    {
        DOC("This type came from UiList.");
        sol::usertype<uilist_entry> ut =
            luna::new_usertype<uilist_entry>(lua, luna::no_bases, luna::no_constructor);
        DOC("Entry whether it's enabled or not. Default is `true`.");
        luna::set(ut, "enable", &uilist_entry::enabled);
        DOC("Entry text");
        luna::set(ut, "txt", &uilist_entry::txt);
        DOC("Entry description");
        luna::set(ut, "desc", &uilist_entry::desc);
        DOC("Entry text of column.");
        luna::set(ut, "ctxt", &uilist_entry::ctxt);
        DOC("Entry text color. Its default color is `c_red_red`, which makes color of the entry same as what `uilist` decides. So if you want to make color different, choose one except `c_red_red`.");
        luna::set_fx(ut, "txt_color", [](uilist_entry& ui_entry, color_id col) {
            ui_entry.text_color = get_all_colors().get(col);
        });
    }

    {
        sol::usertype<query_popup> ut = luna::new_usertype<
            query_popup>(lua, luna::no_bases, luna::constructors<query_popup()>());
        luna::set_fx(ut, "message", [](query_popup& popup, sol::variadic_args va) {
            popup.message("%s", cata::detail::fmt_lua_va(va));
        });
        luna::set_fx(ut, "message_color", [](query_popup& popup, color_id col) {
            popup.default_color(get_all_colors().get(col));
        });
        DOC("Set whether to allow any key");
        luna::set_fx(ut, "allow_any_key", [](query_popup& popup, bool val) {
            popup.allow_anykey(val);
        });
        DOC("Returns selected action");
        luna::set_fx(ut, "query", [](query_popup& popup) { return popup.query().action; });
        DOC("Returns `YES` or `NO`. If ESC pressed, returns `NO`.");
        luna::set_fx(ut, "query_yn", [](query_popup& popup) {
            return popup.context("YESNO").option("YES").option("NO").query().action;
        });
        DOC("Returns `YES`, `NO` or `QUIT`. If ESC pressed, returns `QUIT`.");
        luna::set_fx(ut, "query_ynq", [](query_popup& popup) {
            return popup.context("YESNOQUIT")
                .option("YES")
                .option("NO")
                .option("QUIT")
                .query()
                .action;
        });
    }

    {
        sol::usertype<string_input_popup> ut = luna::new_usertype<
            string_input_popup>(lua, luna::no_bases, luna::constructors<string_input_popup()>());
        DOC("`title` is on the left of input field.");
        luna::set_fx(ut, "title", [](string_input_popup& sipop, const std::string& text) {
            sipop.title(text);
        });
        DOC("`desc` is above input field.");
        luna::set_fx(ut, "desc", [](string_input_popup& sipop, const std::string& text) {
            sipop.description(text);
        });
        DOC("Returns your input.");
        luna::set_fx(ut, "query_str", [](string_input_popup& sipop) {
            sipop.only_digits(false);
            return sipop.query_string();
        });
        DOC("Returns your input, but allows numbers only.");
        luna::set_fx(ut, "query_int", [](string_input_popup& sipop) {
            sipop.only_digits(true);
            return sipop.query_int();
        });
    }

    {
        DOC("Sidebar utility functions.");
        luna::userlib lib = luna::begin_lib(lua, "sidebar");
        DOC("Register a Lua sidebar widget.  ");
        DOC("Takes a table with keys:  ");
        DOC("* `id` (string): Unique widget id.  ");
        DOC("* `draw` (function): `draw(width, height)` returns an array of lines. Each line is a string or a table { text = string, color = Color|string }. `text` may include color tags like <color_red>text</color> for multi-color lines.  ");
        DOC("* `name` (string, optional): Name shown in the sidebar options. Defaults to `id`.  ");
        DOC("* `height` (integer, optional): Height in lines. Use -2 to fill the remaining space. Defaults to 1.  ");
        DOC("* `order` (integer, optional): 1-based position in the sidebar.  ");
        DOC("* `default_toggle` (boolean, optional): Whether the widget is enabled by default. Defaults to true.  ");
        DOC("* `redraw_every_frame` (boolean, optional): Redraw on every frame instead of only on sidebar refresh. Defaults to false.  ");
        DOC("* `panel_visible` (boolean or function, optional): Whether to show the widget. A function is called with no arguments and should return a boolean.  ");
        DOC("* `render` (function, optional): Visibility check used when `panel_visible` is not a function. Called with no arguments; return false to hide the widget.");
        luna::set_fx(lib, "register_widget", [](const sol::table& opts) {
            auto get_opt_int = [&](const char* key, const int fallback) -> int {
                auto obj = opts.get<sol::object>(key);
                if (!obj.valid() || obj == sol::lua_nil) { return fallback; }
                return obj.as<int>();
            };
            auto get_opt_bool = [&](const char* key, const bool fallback) -> bool {
                auto obj = opts.get<sol::object>(key);
                if (!obj.valid() || obj == sol::lua_nil) { return fallback; }
                return obj.as<bool>();
            };
            auto get_opt_optional_int = [&](const char* key) -> std::optional<int> {
                auto obj = opts.get<sol::object>(key);
                if (!obj.valid() || obj == sol::lua_nil) { return std::nullopt; }
                return obj.as<int>();
            };
            auto panel_visible_value = std::optional<bool>{};
            auto panel_visible_fn = std::optional<sol::protected_function>{};
            auto panel_visible_obj = opts.get<sol::object>("panel_visible");
            if (panel_visible_obj.valid() && panel_visible_obj != sol::lua_nil) {
                if (panel_visible_obj.is<sol::function>()) {
                    panel_visible_fn = panel_visible_obj.as<sol::protected_function>();
                } else if (panel_visible_obj.is<bool>()) {
                    panel_visible_value = panel_visible_obj.as<bool>();
                }
            }
            auto draw_fn = opts.get_or<sol::protected_function>("draw", sol::lua_nil);
            auto render_fn = opts.get_or<sol::protected_function>("render", sol::lua_nil);
            auto render_opt =
                render_fn == sol::lua_nil
                    ? std::optional<sol::protected_function>{}
                    : std::optional<sol::protected_function>{render_fn};
            auto widget_opts = cata::lua_sidebar_widgets::widget_options{
                .id = opts.get_or<std::string>("id", ""),
                .name = opts.get_or<std::string>("name", ""),
                .height = get_opt_int("height", 1),
                .order = get_opt_optional_int("order"),
                .default_toggle = get_opt_bool("default_toggle", true),
                .redraw_every_frame = get_opt_bool("redraw_every_frame", false),
                .panel_visible_value = panel_visible_value,
                .panel_visible_fn = panel_visible_fn,
                .draw = draw_fn,
                .render = render_opt,
            };
            cata::lua_sidebar_widgets::register_widget(widget_opts);
            panel_manager::get_manager().sync_lua_panels();
        });
        DOC("Clear all registered Lua sidebar widgets.");
        luna::set_fx(lib, "clear_widgets", []() {
            cata::lua_sidebar_widgets::clear_widgets();
            panel_manager::get_manager().sync_lua_panels();
        });
        DOC("Returns current sidebar layout id (e.g. classic, compact, labels).");
        luna::set_fx(lib, "get_layout_id", []() {
            return panel_manager::get_manager().get_current_layout_id();
        });
        luna::finalize_lib(lib);
    }
}
