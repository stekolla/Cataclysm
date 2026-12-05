#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class tab_navigation {
public:
    struct tab {
        int id;
        std::string label;
    };

    explicit tab_navigation(std::vector<tab> tabs): tabs_(std::move(tabs)) {}

    void add(tab entry) { tabs_.push_back(std::move(entry)); }
    auto tabs() const -> const std::vector<tab>& { return tabs_; }
    auto index() const -> std::size_t { return index_; }
    auto active() const -> std::optional<int> {
        return tabs_.empty() ? std::nullopt : std::optional<int>(tabs_[index_].id);
    }
    auto select(int id) -> bool {
        const auto found = std::ranges::find(tabs_, id, &tab::id);
        if (found == tabs_.end()) { return false; }
        index_ = found - tabs_.begin();
        return true;
    }
    void cycle(bool forward) {
        if (!tabs_.empty()) {
            index_ = forward ? (index_ + 1) % tabs_.size()
                             : (index_ == 0 ? tabs_.size() - 1 : index_ - 1);
        }
    }

private:
    std::vector<tab> tabs_;
    std::size_t index_ = 0;
};
