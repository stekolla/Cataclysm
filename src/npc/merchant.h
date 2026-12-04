#pragma once

#include "calendar.h"
#include "detached_ptr.h"
#include "type_id.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

class avatar;
class item;
class JsonObject;

struct merchant_price_rule {
    std::optional<int> retail_percent;
    std::optional<int> purchase_percent;
};

struct merchant_pricing {
    int retail_percent = 140;
    int purchase_percent = 40;
    std::map<item_category_id, merchant_price_rule> categories;
    std::map<itype_id, merchant_price_rule> items;
};

struct merchant_stock_entry {
    itype_id item;
    item_group_id group;
    int count = 1;
    std::optional<int> charges;
};

struct merchant_stock {
    std::vector<merchant_stock_entry> regular;
    std::vector<merchant_stock_entry> variable;
    auto generate() const -> std::vector<detached_ptr<item>>;
};

struct merchant_unlock {
    std::string id;
    mission_type_id mission;
    bool active_only = false;
    bool include_active = false;
    merchant_stock stock;

    auto eligible(const avatar& customer) const -> bool;
};

class merchant_definition {
public:
    merchant_id id;
    time_duration restock_interval = 3_days;
    merchant_stock stock;
    std::vector<merchant_unlock> unlocks;
    merchant_pricing pricing;
    itype_id currency;
    std::optional<int> currency_count;
    std::vector<itype_id> refused_currencies;

    static void load(const JsonObject& jo);
    static void reset();
    static void check_consistency();
    void check() const;
};
