#pragma once

#include "ui/action_hints.h"
#include "ui/tab_navigation.h"

#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

class settings_list {
public:
    using text_source = std::function<std::string()>;
    using command = std::function<void()>;

    struct action {
        command invoke;
    };
    struct boolean {
        std::function<bool()> get;
        std::function<void(bool)> set;
        text_source display = {};
    };
    struct enumeration {
        text_source get;
        std::function<void(int)> adjust;
        command pick = {};
        text_source annotation = {};
    };
    struct stepper {
        text_source get;
        std::function<void(int)> adjust;
    };
    struct numeric {
        std::function<int()> get;
        std::function<void(int)> set;
        int minimum;
        int maximum;
        int step = 1;
    };
    struct numeric_editor {
        text_source display;
        std::function<void(int)> adjust;
        text_source edit_value;
        std::function<std::optional<std::string>(const std::string&)> submit;
    };
    struct text {
        text_source get;
        std::function<void(const std::string&)> set;
        int max_length;
    };
    struct read_only {
        text_source get;
    };
    struct heading {};
    struct category {
        bool expanded = false;
    };
    struct separator {};
    using control = std::variant<
        action, boolean, enumeration, stepper, numeric, numeric_editor, text, read_only, heading,
        category, separator>;

    struct row {
        std::string label;
        control value;
        text_source description = {};
        std::function<bool()> enabled = {};
        std::function<bool()> visible = {};
        bool inspect_when_disabled = false;
        std::optional<int> parent = std::nullopt;
    };

    struct layout {
        int max_width = 86;
        int max_rows = 0;
        int label_percent = 34;
        int description_rows = 3;
        bool detail_pane = false;
        int controls_percent = 55;
        int min_controls_width = 0;
    };

    struct edit_request {
        const std::string& title;
        std::string value;
        int max_length;
        bool numeric;
    };
    using editor = std::function<std::optional<std::string>(const edit_request&)>;

    struct page_host {
        int header_rows;
        std::function<void(const catacurses::window&)> draw_frame;
        std::function<bool()> confirm_exit;
        command on_resize = {};
        command draw_overlay = {};
        int right_panel_width = 0;
        int max_controls_width = 0;
    };

    settings_list(std::string title, std::string category);
    settings_list(std::string title, std::string category, layout preferences);

    /// The row-only overload uses the first page, whether named or unnamed.
    auto add_page(std::string label) -> int;
    auto add_row(row entry) -> int;
    auto add_row(int page_id, row entry) -> int;
    void add_shortcut(action_hint hint, command invoke);
    void bind_row(action_hint hint, int row_id);
    void select(int row_id);
    void accept();
    auto run(const command& on_page_change = {}) -> bool;
    auto run_in_page(const page_host& host) -> bool;

    // Interaction state and dispatch are independent of the window and editor.
    void set_page_size(int size);
    auto selection() const -> int;
    auto focused_description() const -> std::string;
    auto scroll_offset() const -> int;
    auto handle_action(const std::string& id, const editor& edit) -> std::optional<std::string>;

private:
    struct shortcut {
        action_hint hint;
        std::variant<command, int> target;
    };
    struct page_state {
        std::vector<int> rows;
        int selected = -1;
        int offset = 0;
    };
    enum class outcome { waiting, accepted, canceled };

    std::string title_;
    std::string category_;
    layout layout_;
    std::vector<row> rows_;
    tab_navigation tabs_{{}};
    std::vector<page_state> pages_{1};
    std::vector<int> visible_;
    std::vector<shortcut> shortcuts_;
    int page_size_ = 1;
    outcome outcome_ = outcome::waiting;

    auto active_page() const -> const page_state&;
    auto active_page() -> page_state&;
    auto selectable(int row_id) const -> bool;
    auto shortcut_available(const shortcut& binding) const -> bool;
    void refresh();
    void navigate(const std::string& id);
    auto activate(row& entry, int direction, const editor& edit) -> std::optional<std::string>;
    auto run_menu(const command& on_page_change, const page_host* host) -> bool;
};
