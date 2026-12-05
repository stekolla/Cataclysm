#pragma once

#include "type_id.h"

#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

class addiction;
class Character;
class JsonObject;
class profession;
class scenario;

namespace newcharacter {
struct background;
using background_id = string_id<background>;

struct creation_selection {
    std::vector<background_id> experiences;
    std::set<trait_id> traits;
};

void load_background(const JsonObject& jo, const std::string& src);
void reset_backgrounds();
void check_backgrounds();
auto starting_skills(const profession& prof, std::span<const background_id> selections)
    -> std::map<skill_id, int>;
auto starting_traits(
    const scenario& scen, const profession& prof, const creation_selection& selection)
    -> std::set<trait_id>;
auto starting_addictions(const profession& prof, const creation_selection& selection)
    -> std::vector<addiction>;
auto background_compatible(
    const background_id& id, const scenario& scen, const profession& prof, bool male,
    const creation_selection& selection) -> bool;

/** Adds mandatory scenario and profession traits unless character already has them. */
void add_traits(Character& ch);
/**
 * Adds scenario and profession perks
 * Currently the only way to get perks in the basegame
 */
void add_perks(Character& ch);
/** Adds configured default mutation traits when their mutation type is missing. */
auto add_default_mutation_type_traits(Character& ch) -> void;

/** Returns true if character has a conflicting trait to the bionic. */
bool bionic_has_conflict(const Character& ch, const bionic_id& b);
/** Returns true if character has a conflicting trait to the entered trait. */
bool has_conflicting_trait(const Character& ch, const trait_id& t);
/** Returns true if charcater has a trait which upgrades into the entered trait. */
bool has_lower_trait(const Character& ch, const trait_id& t);
/** Returns true if character has a trait which is an upgrade of the entered trait. */
bool has_higher_trait(const Character& ch, const trait_id& t);
/** Returns true if character has a trait that shares a type with the entered trait. */
bool has_same_type_trait(const Character& ch, const trait_id& t);
/**
 * Returns the trait that picking @p t replaces when they share a mutation type that swaps on
 * conflict (e.g. a new skin tone replaces the old one), or nothing if there is no such trait.
 */
auto find_swapped_trait(const Character& ch, const trait_id& t) -> std::optional<trait_id>;
} // namespace newcharacter
