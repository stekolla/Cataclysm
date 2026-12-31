#pragma once

#include "color.h"
#include "translations.h"
#include "ui/tab_navigation.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace catacurses {
class window;
} // namespace catacurses
using text_grid = catacurses::window;

class detail_list {
public:
    enum class selection_mode { browse, single, multiple };

    struct entry {
        int id;
        std::string label;
        std::string detail_title;
        std::string details;
        bool muted = false; // Presentation only; actions each determine their own availability.
        nc_color color = c_white;
        std::optional<int> shortcut = std::nullopt; // Direct CONFIRM, including on other tabs.
        bool committed = false;
    };

    struct section {
        std::string label;
        std::vector<entry> entries;
    };

    struct page {
        tab_navigation::tab tab;
        std::string empty_text;
        std::vector<entry> entries;
        std::function<std::string(int)> describe = {};
        std::vector<section> sections = {};
    };

    struct layout {
        int max_width = 110;
        int max_height = 36;
        int list_percent = 0; // Automatic width based on whether the list is grouped.
        bool directional_tabs = false;
        bool local_shortcuts = false;
        selection_mode indicators = selection_mode::browse;
    };

    struct action {
        std::string id;
        translation label;
        std::function<bool(std::optional<int>)> invoke;         // Return true to close.
        std::function<bool(std::optional<int>)> available = {}; // No predicate means always
                                                                // available.
    };

    struct result {
        std::string action;
        std::optional<int> entry_id;
    };

    struct page_host {
        int header_rows;
        std::function<void(const text_grid&)> draw_frame;
        std::function<bool()> confirm_exit;
        int right_panel_width = 0;
        std::function<void()> on_resize = {};
        std::function<void()> draw_overlay = {};
    };

    detail_list(
        std::string title, std::string context, std::vector<page> pages, layout preferences);

    void add_action(action command);
    void set_summary(std::string summary);
    auto summary_lines(int width, int max_rows) const -> std::vector<std::string>;
    void refresh_detail() { refresh_details(false); }
    auto set_entries(int tab, std::vector<entry> entries) -> bool;
    // Set filtered when the underlying collection has entries excluded by an active filter.
    auto set_sections(int tab, std::vector<section> sections, bool filtered = false) -> bool;
    auto select_entry(int id, std::optional<int> tab = std::nullopt) -> bool;
    auto active_tab() const -> std::optional<int> { return tabs_.active(); }
    auto selected_id() const -> std::optional<int>;
    auto list_offset() const -> int { return list_offset_; }
    auto detail_offset() const -> int { return detail_offset_; }
    void set_viewport(int list_rows, int detail_rows, int detail_width);
    auto dispatch(const std::string& input, std::optional<int> key = std::nullopt)
        -> std::optional<result>;
    auto run() -> result;
    auto run_in_page(const page_host& host) -> result;

private:
    struct list_row {
        int entry_index;
        std::string heading;
    };
    auto replace_entries(
        int tab, std::vector<entry> entries, std::vector<list_row> rows, bool filtered) -> bool;
    static auto flatten(std::vector<section> sections, std::vector<entry>& entries)
        -> std::vector<list_row>;
    auto selected_index() const -> int;
    auto selected_entry() const -> const entry*;
    auto has_entries() const -> bool;
    auto shortcut_entry(int key) const -> const entry*;
    auto has_action(const std::string& id) const -> bool;
    auto invoke_action(const std::string& input, std::optional<int> id) -> std::optional<result>;
    void show_selection();
    void refresh_details(bool reset_scroll);
    void reflow_details(bool reset_scroll);
    auto run_menu(const page_host* host) -> result;

    std::string title_;
    std::string summary_;
    std::string context_;
    tab_navigation tabs_;
    std::vector<page> pages_;
    std::vector<std::optional<int>> selections_;
    std::vector<std::vector<list_row>> rows_;
    std::vector<bool> filtered_;
    layout layout_;
    std::vector<action> actions_;
    int list_rows_ = 1;
    int list_offset_ = 0;
    int detail_width_ = 1;
    int detail_rows_ = 1;
    int detail_offset_ = 0;
    std::string detail_text_;
    std::vector<std::string> detail_lines_;
};
