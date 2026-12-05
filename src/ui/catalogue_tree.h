#pragma once

#include "catacharset.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace catalogue {
struct browsing_state {
    std::set<std::string> expanded;
    std::string focus;
    bool initialized = false;
};

// Like settings_list, a group takes focus and toggles without activating the caller's entry.
// Unlike settings_list, a catalogue is rebuilt from filtered data and may have many levels.
class tree {
public:
    struct node {
        std::string id;
        std::string label;
        int parent;
        int entry;
        int depth;
        bool group;
        int count = 0;
        bool expanded = false;

        auto prefix() const -> std::string {
            return std::string(depth * 2, ' ') + (group ? (expanded ? "- " : "+ ") : "  ");
        }

        auto heading(int width) const -> std::string {
            const std::string start = prefix();
            const std::string suffix = expanded ? "" : " (" + std::to_string(count) + ")";
            return start
                 + utf8_truncate(label, std::max(0, width - utf8_width(start) - utf8_width(suffix)))
                 + suffix;
        }
    };

    void clear() {
        nodes_.clear();
        ids_.clear();
        visible_.clear();
    }

    auto add_group(const std::string& id, const std::string& label, int parent = -1, int entry = -1)
        -> int {
        if (const auto found = ids_.find(id); found != ids_.end()) { return found->second; }
        return add(id, label, parent, entry, true);
    }

    void add_entry(const std::string& id, int entry, int parent = -1) {
        if (!ids_.contains(id)) { add(id, {}, parent, entry, false); }
    }

    void open_initial(
        browsing_state& state, const std::function<bool(int)>& prefer_entry = {}) const {
        if (state.initialized) { return; }
        int index = lookup(state.focus);
        if (index == -1) {
            const auto leaf = [](const node& item) { return !item.group; };
            auto first = nodes_.end();
            if (prefer_entry) {
                first = std::ranges::find_if(nodes_, [&](const node& item) {
                    return leaf(item) && prefer_entry(item.entry);
                });
            }
            if (first == nodes_.end()) { first = std::ranges::find_if(nodes_, leaf); }
            if (first == nodes_.end()) { return; }
            index = first - nodes_.begin();
            state.focus = first->id;
        }
        for (int parent = nodes_[index].parent; parent != -1; parent = nodes_[parent].parent) {
            if (nodes_[parent].entry < 0) {
                state.expanded.insert(nodes_[parent].id);
            } else {
                state.focus = nodes_[parent].id;
            }
        }
        state.initialized = true;
    }

    void refresh(
        const std::string& focus, const std::function<bool(const node&)>& is_expanded,
        const std::function<std::string(int)>& entry_key) {
        std::vector<std::set<std::string>> counts(nodes_.size());
        std::set<std::string> total;
        for (const node& entry : nodes_) {
            if (entry.group) { continue; }
            const std::string key = entry_key(entry.entry);
            total.insert(key);
            for (int parent = entry.parent; parent != -1; parent = nodes_[parent].parent) {
                counts[parent].insert(key);
            }
        }
        count_ = total.size();
        visible_.clear();
        std::vector<std::vector<int>> children(nodes_.size() + 1);
        std::vector<bool> shown(nodes_.size());
        for (int i = 0; i < static_cast<int>(nodes_.size()); ++i) {
            node& entry = nodes_[i];
            entry.count = counts[i].size();
            entry.expanded = entry.group && is_expanded(entry);
            if (!entry.group || entry.count > 0) { children[entry.parent + 1].push_back(i); }
        }
        const auto visit = [&](const auto& self, int parent) -> void {
            for (const int index : children[parent + 1]) {
                shown[index] = true;
                visible_.push_back(index);
                if (nodes_[index].expanded) { self(self, index); }
            }
        };
        visit(visit, -1);
        int index = lookup(focus);
        while (index != -1 && !shown[index]) { index = nodes_[index].parent; }
        if (index != -1) {
            selected_ = std::ranges::find(visible_, index) - visible_.begin();
        } else {
            selected_ = std::clamp(selected_, 0, std::max(0, rows() - 1));
        }
    }

    auto navigate(
        const std::string& action, int page_rows, const std::function<void(const node&)>& toggle)
        -> bool {
        if (visible_.empty()) { return false; }
        const node& entry = *focused();
        if (action == "UP") {
            selected_ = selected_ > 0 ? selected_ - 1 : rows() - 1;
        } else if (action == "DOWN") {
            selected_ = (selected_ + 1) % rows();
        } else if (action == "PAGE_UP" || action == "PAGE_DOWN") {
            const int step = std::max(1, page_rows - 1);
            selected_ = std::clamp(selected_ + (action == "PAGE_UP" ? -step : step), 0, rows() - 1);
        } else if (action == "HOME" || action == "END") {
            selected_ = action == "HOME" ? 0 : rows() - 1;
        } else if (action == "RIGHT") {
            if (entry.group) {
                if (entry.expanded) {
                    ++selected_;
                } else {
                    toggle(entry);
                }
            }
        } else if (action == "LEFT") {
            if (entry.expanded) {
                toggle(entry);
            } else if (entry.parent != -1) {
                selected_ = std::ranges::find(visible_, entry.parent) - visible_.begin();
            }
        } else if (action == "CONFIRM" && entry.group) {
            toggle(entry);
        } else {
            return false;
        }
        return true;
    }

    auto rows() const -> int { return visible_.size(); }
    auto count() const -> int { return count_; }
    auto selected() const -> int { return selected_; }
    auto at(int row) const -> const node& { return nodes_[visible_[row]]; }
    auto focused() const -> const node* { return rows() == 0 ? nullptr : &at(selected_); }
    auto focus_id() const -> std::string { return focused() ? focused()->id : std::string{}; }

    void scroll_to_focus(int& offset, int page_rows) const {
        offset = std::clamp(offset, 0, std::max(0, rows() - page_rows));
        if (selected_ < offset) { offset = selected_; }
        if (selected_ >= offset + page_rows) { offset = selected_ - page_rows + 1; }
    }

private:
    std::vector<node> nodes_;
    std::vector<int> visible_;
    std::map<std::string, int> ids_;
    int selected_ = 0;
    int count_ = 0;

    auto lookup(const std::string& id) const -> int {
        const auto found = ids_.find(id);
        return found == ids_.end() ? -1 : found->second;
    }

    auto add(const std::string& id, const std::string& label, int parent, int entry, bool group)
        -> int {
        const int index = nodes_.size();
        nodes_.push_back(
            {id, label, parent, entry, parent == -1 ? 0 : nodes_[parent].depth + 1, group});
        ids_.emplace(id, index);
        return index;
    }
};
} // namespace catalogue
