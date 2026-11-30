#pragma once

#include <algorithm>
#include <cmath>

namespace bionic_surgery {

struct training {
    bool medical = false;
    bool specialist = false;

    auto bonus() const -> int { return 9 * medical + 19 * specialist; }
    auto protection() const -> int { return specialist ? 2 : medical ? 1 : 0; }
};

struct operator_skills {
    int intelligence;
    int first_aid;
    int electronics;
    int mechanics;
    int computers;
    training qualifications;
};

struct procedure {
    int difficulty;
    bool autodoc = false;
    bool removal = false;
    bool installation_data = false;

    auto chance_difficulty() const -> int { return difficulty + (removal ? 2 : 0); }
};

struct assessment {
    procedure operation;
    float skill;
    int chance;
    int protection;
    bool debug;
};

inline auto effective_skill(
    const operator_skills& skills, const procedure& operation, float environment) -> float {
    const auto technical =
        operation.autodoc
            ? 3 * skills.computers + 2 * skills.electronics + 3 * skills.first_aid
            : 3 * skills.electronics + skills.mechanics + 4 * skills.first_aid;
    const auto skill = (4 * skills.intelligence + technical + skills.qualifications.bonus()) / 5.0f;
    const auto protocol_floor =
        operation.autodoc && !operation.removal && operation.installation_data ? 22.0f : 0.0f;
    return std::max(skill, protocol_floor) * environment;
}

inline auto success_chance(float skill, int difficulty) -> int {
    if (skill <= 0) { return 0; }
    const auto burden = (2.0 + difficulty) / skill;
    return static_cast<int>(100.0 / (1.0 + std::pow(burden, 3.2)));
}

/// Positive margins succeed; every failed roll has a negative margin.
inline auto roll_margin(int chance, int roll) -> int {
    return chance >= roll ? chance - roll + 1 : chance - roll;
}

inline auto complication_level(int difficulty, int margin, float skill) -> int {
    return static_cast<int>(std::sqrt(std::abs(margin) * 4.0 * difficulty / std::max(0.4f, skill)));
}

inline auto protected_level(int severity, int protection) -> int {
    return std::clamp(severity - protection, 0, 5);
}

/// In-progress operations in older saves stored the unadjusted score.
inline auto saved_skill(int raw_skill, int effective_hundredths) -> float {
    return effective_hundredths >= 0
             ? effective_hundredths / 100.0f
             : std::max(raw_skill / 10.0f, raw_skill - 40.0f);
}

} // namespace bionic_surgery
