#pragma once

#include "output.h"
#include "requirements.h"
#include "string_formatter.h"
#include "string_utils.h"
#include "translations.h"
#include "ui/text_viewport.h"

#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace catalogue {
inline auto requirement_status(bool met) -> std::string {
    return colorize(met ? "[x]" : "[ ]", met ? c_green : c_light_red);
}

inline auto skill_requirement(const std::string& skill, int current, int needed) -> std::string {
    return string_format(
        _("%1$s %2$s %3$d/%4$d"), requirement_status(current >= needed), skill, current, needed);
}

inline auto has_missing_requirement(const auto& groups) -> bool {
    return std::ranges::any_of(groups, [](const auto& alternatives) {
        return std::ranges::none_of(alternatives, [](const auto& option) {
            return option.available == available_status::a_true;
        });
    });
}

// Call after can_make_with_inventory has refreshed availability for the displayed batch.
inline void append_requirements(
    std::vector<std::string>& lines, int width, const auto& groups, int batch = 1,
    const std::string& highlight = {}, bool show_all = true) {
    for (const auto& alternatives : groups) {
        std::vector<std::string> options;
        int available = 0;
        std::string first_available;
        std::set<std::pair<std::string, available_status>> seen;
        for (const auto& option : alternatives) {
            const std::string name = option.to_string(batch);
            if (!seen.emplace(name, option.available).second) { continue; }
            const bool met = option.available == available_status::a_true;
            const auto color = met ? c_white : c_light_gray;
            options.push_back(
                requirement_status(met) + " "
                + colorize(name, !highlight.empty() && lcmatch(name, highlight)
                                     ? yellow_background(color)
                                     : color));
            if (met) {
                ++available;
                if (first_available.empty()) { first_available = options.back(); }
            }
        }
        const auto append = [&](const auto& wrapped) {
            for (const auto& line : wrapped) { lines.push_back("  " + line); }
        };
        if (!show_all && options.size() > 6) {
            append(foldstring(
                requirement_status(available > 0) + " "
                    + string_format(
                        _("Any one of %1$d options (%2$d available)"), options.size(), available),
                width - 2));
            if (!first_available.empty()) { append(foldstring(first_available, width - 2)); }
            continue;
        }
        std::string combined;
        for (const auto& option : options) {
            if (!combined.empty()) { combined += _(" OR "); }
            combined += option;
        }
        const auto folded = foldstring(combined, width - 2);
        if (options.size() <= 3 && folded.size() <= 2) {
            append(folded);
        } else {
            if (options.size() > 3) {
                append(foldstring(
                    string_format(_("Any one of %d options:"), options.size()), width - 2));
            }
            for (size_t i = 0; i < options.size(); ++i) {
                append(foldstring(
                    i == 0 ? options[i] : string_format(_("OR %s"), options[i]), width - 2));
            }
        }
    }
}

inline void append_tools(
    std::vector<std::string>& lines, int width, const requirement_data& req, int batch = 1,
    bool show_all = true) {
    if (req.get_qualities().empty() && req.get_tools().empty()) { return; }
    lines.push_back(text_viewport::section_heading(_("Tools")));
    append_requirements(lines, width, req.get_qualities(), 1, {}, show_all);
    append_requirements(lines, width, req.get_tools(), batch, {}, show_all);
    lines.emplace_back();
}

inline void append_components(
    std::vector<std::string>& lines, int width, const requirement_data& req,
    const std::string& heading, int batch = 1, const std::string& highlight = {},
    bool show_all = true) {
    if (req.get_components().empty()) { return; }
    lines.push_back(text_viewport::section_heading(heading));
    append_requirements(lines, width, req.get_components(), batch, highlight, show_all);
    lines.emplace_back();
}
} // namespace catalogue
