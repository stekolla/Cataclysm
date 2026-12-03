#pragma once

#include "calendar.h"
#include "type_id.h"

#include <map>

class JsonIn;
class JsonOut;
struct needs_rates;

// Separate struct for nutrients so that we can easily perform arithmetic on
// them
struct nutrients {
    /** amount of kcal this food has */
    int kcal = 0;

    /** vitamins potentially provided by this comestible (if any) */
    std::map<vitamin_id, int> vitamins;

    /** Replace the values here with the minimum (or maximum) of themselves and the corresponding
     * values taken from r. */
    void min_in_place(const nutrients& r);
    void max_in_place(const nutrients& r);

    int get_vitamin(const vitamin_id&) const;

    bool operator==(const nutrients& r) const;
    bool operator!=(const nutrients& r) const { return !(*this == r); }

    nutrients& operator+=(const nutrients& r);
    nutrients& operator-=(const nutrients& r);
    nutrients& operator*=(int r);
    nutrients& operator/=(int r);

    friend nutrients operator*(nutrients l, int r) {
        l *= r;
        return l;
    }

    friend nutrients operator/(nutrients l, int r) {
        l /= r;
        return l;
    }
};

// Pending non-caloric nutrients and the most recent caloric meal.
class stomach_contents {
public:
    void ingest(const nutrients& ingested);
    auto digest(const needs_rates& metabolic_rates, int five_mins) -> std::map<vitamin_id, int>;
    void empty();
    auto has_recent_caloric_meal() const -> bool;

    void serialize(JsonOut& json) const;
    void deserialize(JsonIn& json);

private:
    std::map<vitamin_id, int> pending_nutrients;
    time_point last_caloric_meal = calendar::before_time_starts;
};
