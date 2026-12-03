#include "stomach.h"

#include "cata_utility.h"
#include "character.h"
#include "json.h"
#include "vitamin.h"

#include <algorithm>
#include <cmath>
#include <utility>

void nutrients::min_in_place(const nutrients& r) {
    kcal = std::min(kcal, r.kcal);
    for (const auto& vit_obj : vitamin::all()) {
        const vitamin_id& vit = vit_obj.id;
        int other = r.get_vitamin(vit);
        if (other == 0) {
            vitamins.erase(vit);
        } else {
            auto our_vit = vitamins.find(vit);
            if (our_vit != vitamins.end()) { our_vit->second = std::min(our_vit->second, other); }
        }
    }
}

void nutrients::max_in_place(const nutrients& r) {
    kcal = std::max(kcal, r.kcal);
    for (const vitamin& vit_obj : vitamin::all()) {
        const vitamin_id& vit = vit_obj.id;
        int other = r.get_vitamin(vit);
        if (other != 0) {
            int& val = vitamins[vit];
            val = std::max(val, other);
        }
    }
}

auto nutrients::get_vitamin(const vitamin_id& vit) const -> int {
    auto it = vitamins.find(vit);
    if (it == vitamins.end()) { return 0; }
    return it->second;
}

auto nutrients::operator==(const nutrients& r) const -> bool {
    if (kcal != r.kcal) { return false; }
    // Can't just use vitamins == r.vitamins, because there might be zero
    // entries in the map, which need to compare equal to missing entries.
    for (const vitamin& vit_obj : vitamin::all()) {
        const vitamin_id& vit = vit_obj.id;
        if (get_vitamin(vit) != r.get_vitamin(vit)) { return false; }
    }
    return true;
}

auto nutrients::operator+=(const nutrients& r) -> nutrients& {
    kcal += r.kcal;
    for (const std::pair<const vitamin_id, int>& vit : r.vitamins) {
        vitamins[vit.first] += vit.second;
    }
    return *this;
}

auto nutrients::operator-=(const nutrients& r) -> nutrients& {
    kcal -= r.kcal;
    for (const std::pair<const vitamin_id, int>& vit : r.vitamins) {
        vitamins[vit.first] -= vit.second;
    }
    return *this;
}

auto nutrients::operator*=(int r) -> nutrients& {
    kcal *= r;
    for (std::pair<const vitamin_id, int>& vit : vitamins) { vit.second *= r; }
    return *this;
}

auto nutrients::operator/=(int r) -> nutrients& {
    kcal = divide_round_up(kcal, r);
    for (std::pair<const vitamin_id, int>& vit : vitamins) {
        vit.second = divide_round_up(vit.second, r);
    }
    return *this;
}

void stomach_contents::serialize(JsonOut& json) const {
    json.start_object();
    json.member("vitamins", pending_nutrients);
    json.member("last_caloric_meal", last_caloric_meal);
    json.end_object();
}

void stomach_contents::deserialize(JsonIn& json) {
    JsonObject jo = json.get_object();
    jo.allow_omitted_members();
    empty();
    jo.read("vitamins", pending_nutrients);
    std::erase_if(pending_nutrients, [](const auto& entry) { return !entry.first.is_valid(); });
    if (!jo.read("last_caloric_meal", last_caloric_meal) && jo.get_int("calories", 0) > 0) {
        jo.read("last_ate", last_caloric_meal);
    }
}

void stomach_contents::ingest(const nutrients& ingested) {
    for (const auto& [id, amount] : ingested.vitamins) {
        if (amount != 0) { pending_nutrients[id] += amount; }
    }
    if (ingested.kcal > 0) { last_caloric_meal = calendar::turn; }
}

auto stomach_contents::digest(const needs_rates& metabolic_rates, int five_mins)
    -> std::map<vitamin_id, int> {
    auto digested = std::map<vitamin_id, int>{};
    const auto minimum = std::lround(100.0 / 24.0 * metabolic_rates.hunger);
    const auto fraction = 0.05f * metabolic_rates.hunger;
    for (auto& [id, pending] : pending_nutrients) {
        const auto amount =
            std::min<long>(pending, five_mins * std::max(minimum, std::lround(pending * fraction)));
        if (amount != 0) { digested.emplace(id, amount); }
        pending -= amount;
    }
    std::erase_if(pending_nutrients, [](const auto& entry) { return entry.second == 0; });
    return digested;
}

void stomach_contents::empty() {
    pending_nutrients.clear();
    last_caloric_meal = calendar::before_time_starts;
}

auto stomach_contents::has_recent_caloric_meal() const -> bool {
    return last_caloric_meal != calendar::before_time_starts && last_caloric_meal <= calendar::turn
        && calendar::turn - last_caloric_meal <= 1_hours;
}
