#include "../catch/catch.hpp"
#include "character/bionic_surgery.h"

#include <array>

/// Count every possible die roll to verify the displayed percentage, including guaranteed outcomes.
TEST_CASE("bionic_surgery_roll_matches_displayed_chance", "[unit][bionics]") {
    for (const auto chance : {0, 1, 50, 99, 100}) {
        auto successes = 0;
        for (auto roll = 1; roll <= 100; ++roll) {
            const auto margin = bionic_surgery::roll_margin(chance, roll);
            CHECK(margin != 0);
            successes += margin > 0;
        }
        CHECK(successes == chance);
    }
}

/// Compare representative operators at the same three difficulties to pin the intended balance.
TEST_CASE("bionic_surgery_balance_by_operator", "[unit][bionics]") {
    using namespace bionic_surgery;
    const auto general = operator_skills{
        .intelligence = 9,
        .first_aid = 5,
        .electronics = 1,
        .mechanics = 1,
        .computers = 0,
        .qualifications = {.medical = true}};
    const auto learner = operator_skills{
        .intelligence = 8,
        .first_aid = 1,
        .electronics = 1,
        .mechanics = 0,
        .computers = 1,
        .qualifications = {}};
    const auto experienced = operator_skills{
        .intelligence = 10,
        .first_aid = 5,
        .electronics = 6,
        .mechanics = 0,
        .computers = 6,
        .qualifications = {}};
    const auto specialist = operator_skills{
        .intelligence = 10,
        .first_aid = 7,
        .electronics = 5,
        .mechanics = 3,
        .computers = 0,
        .qualifications = {.medical = true, .specialist = true}};
    const auto chance_at = [](const auto& skills, const auto& operation, float infrastructure) {
        return success_chance(
            effective_skill(skills, operation, infrastructure), operation.chance_difficulty());
    };
    const auto verify = [&](const auto& skills, bool autodoc, float infrastructure) {
        return std::array{
            chance_at(skills, procedure{.difficulty = 3, .autodoc = autodoc}, infrastructure),
            chance_at(skills, procedure{.difficulty = 8, .autodoc = autodoc}, infrastructure),
            chance_at(skills, procedure{.difficulty = 12, .autodoc = autodoc}, infrastructure)};
    };
    CHECK(verify(general, false, 1.0f) == std::array{96, 73, 48});
    CHECK(verify(learner, true, 1.0f) == std::array{81, 32, 14});
    CHECK(verify(experienced, true, 1.0f) == std::array{98, 84, 65});
    CHECK(verify(specialist, false, 1.0f) == std::array{99, 93, 82});
    CHECK(verify(specialist, false, 1.3f) == std::array{99, 97, 91});
}

/// An installation protocol helps a novice without replacing an expert's better judgment.
TEST_CASE("bionic_surgery_protocol_is_a_floor", "[unit][bionics]") {
    using namespace bionic_surgery;
    const auto novice = operator_skills{
        .intelligence = 8,
        .first_aid = 0,
        .electronics = 0,
        .mechanics = 0,
        .computers = 0,
        .qualifications = {}};
    const auto expert = operator_skills{
        .intelligence = 11,
        .first_aid = 8,
        .electronics = 8,
        .mechanics = 0,
        .computers = 8,
        .qualifications = {.specialist = true}};
    const auto surgery = procedure{.difficulty = 10, .autodoc = true};
    const auto guided = procedure{.difficulty = 10, .autodoc = true, .installation_data = true};
    const auto removal = procedure{.difficulty = 10, .autodoc = true, .removal = true};
    const auto skill = effective_skill(novice, surgery, 1.0f);
    CHECK(success_chance(effective_skill(novice, guided, 1.0f), guided.chance_difficulty())
          > success_chance(skill, surgery.chance_difficulty()));
    CHECK(effective_skill(expert, guided, 1.0f) == effective_skill(expert, surgery, 1.0f));
    CHECK(success_chance(skill, removal.chance_difficulty())
          < success_chance(skill, surgery.chance_difficulty()));
}

/// Training softens a complication but even a specialist can botch a difficult procedure.
TEST_CASE("bionic_surgery_training_does_not_prevent_all_faults", "[unit][bionics]") {
    using namespace bionic_surgery;
    const auto doctor = training{.medical = true};
    const auto specialist = training{.specialist = true};
    const auto severity = complication_level(12, -13, 20.0f);
    CHECK(protected_level(severity, doctor.protection()) >= 4);
    CHECK(protected_level(severity, specialist.protection()) < 4);
    CHECK(protected_level(complication_level(12, -40, 20.0f), specialist.protection()) >= 4);
}
