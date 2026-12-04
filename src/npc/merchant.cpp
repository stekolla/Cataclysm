#include "npc/merchant.h"

#include "assign.h"
#include "avatar.h"
#include "debug.h"
#include "item.h"
#include "item_category.h"
#include "item_factory.h"
#include "item_group.h"
#include "json.h"
#include "mission.h"
#include "string_formatter.h"

#include <algorithm>
#include <set>
#include <utility>

namespace {

auto definitions = std::map<merchant_id, merchant_definition>{};

auto load_price_percent(const JsonObject& jo, const std::string& field, int min, int max)
    -> std::optional<int> {
    if (!jo.has_member(field)) { return std::nullopt; }
    const auto value = jo.get_int(field);
    if (value < min || value > max) {
        jo.throw_error(string_format("%s must be between %d and %d", field, min, max), field);
    }
    return value;
}

auto load_price_rule(const JsonObject& jo) -> merchant_price_rule {
    return {
        .retail_percent = load_price_percent(jo, "retail_percent", 100, 1000),
        .purchase_percent = load_price_percent(jo, "purchase_percent", 0, 80),
    };
}

auto load_merchant_pricing(const JsonObject& jo) -> merchant_pricing {
    auto profile = merchant_pricing{};
    const auto defaults = load_price_rule(jo);
    if (defaults.retail_percent) { profile.retail_percent = *defaults.retail_percent; }
    if (defaults.purchase_percent) { profile.purchase_percent = *defaults.purchase_percent; }
    if (jo.has_member("categories")) {
        for (const auto member : jo.get_object("categories")) {
            profile.categories
                .emplace(item_category_id(member.name()), load_price_rule(member.get_object()));
        }
    }
    if (jo.has_member("items")) {
        for (const auto member : jo.get_object("items")) {
            profile.items.emplace(itype_id(member.name()), load_price_rule(member.get_object()));
        }
    }
    return profile;
}

auto load_stock(const JsonObject& jo, const std::string& field, bool variable)
    -> std::vector<merchant_stock_entry> {
    auto result = std::vector<merchant_stock_entry>{};
    if (!jo.has_member(field)) { return result; }
    for (const auto value : jo.get_array(field)) {
        const auto entry = value.get_object();
        if (entry.has_member("item") == entry.has_member("group")
            || (variable && !entry.has_member("group"))) {
            entry.throw_error(
                "Stock requires either an item or a group; variable stock requires a group");
        }
        auto stock = merchant_stock_entry{
            .item = itype_id(entry.get_string("item", "")),
            .group = item_group_id(entry.get_string("group", "")),
            .count = entry.get_int("count", 1),
            .charges = std::nullopt,
        };
        if (entry.has_member("charges")) {
            stock.charges = entry.get_int("charges");
            if (*stock.charges <= 0 || stock.item.is_empty()) {
                entry.throw_error("Positive charges require an item", "charges");
            }
        }
        if (stock.count <= 0 || (stock.item.is_empty() && stock.group.is_empty())) {
            entry.throw_error("Stock requires a nonempty identifier and a positive count");
        }
        result.push_back(std::move(stock));
    }
    return result;
}

auto load_stock(const JsonObject& jo) -> merchant_stock {
    return {
        .regular = load_stock(jo, "regular_stock", false),
        .variable = load_stock(jo, "variable_stock", true),
    };
}

auto deterministic(const Item_spawn_data* data, std::set<item_group_id>& visited) -> bool;

auto deterministic_group(const item_group_id& id, std::set<item_group_id>& visited) -> bool {
    if (!visited.insert(id).second) { return false; }
    const auto valid = deterministic(item_controller->get_group(id), visited);
    visited.erase(id);
    return valid;
}

auto deterministic(const Item_spawn_data* data, std::set<item_group_id>& visited) -> bool {
    if (const auto* group = dynamic_cast<const Item_group*>(data)) {
        return group->type == Item_group::G_COLLECTION
            && std::ranges::all_of(group->entries(), [&](const auto& entry) {
                   return entry->probability == 100 && deterministic(entry.get(), visited);
               });
    }
    const auto* entry = dynamic_cast<const Single_item_creator*>(data);
    if (!entry || entry->type == Single_item_creator::S_NONE) { return false; }
    if (entry->modifier) {
        const auto& mod = *entry->modifier;
        if (mod.count.first != mod.count.second || mod.charges.first != mod.charges.second
            || (mod.container && !deterministic(mod.container.get(), visited))
            || (mod.contents && !deterministic(mod.contents.get(), visited))) {
            return false;
        }
    }
    return entry->type == Single_item_creator::S_ITEM
        || deterministic_group(item_group_id(entry->id), visited);
}

void check_stock(const merchant_id& id, const merchant_stock& stock) {
    for (const auto& entry : stock.regular) {
        if (!entry.item.is_empty()) {
            if (!entry.item.is_valid() || (entry.charges && !entry.item->count_by_charges())) {
                debugmsg("Merchant %s has an invalid item or charge quantity for %s", id.c_str(),
                         entry.item.c_str());
            }
        } else {
            auto visited = std::set<item_group_id>{};
            if (!deterministic_group(entry.group, visited)) {
                debugmsg("Merchant %s regular stock group %s must be a deterministic collection",
                         id.c_str(), entry.group.c_str());
            }
        }
    }
    for (const auto& entry : stock.variable) {
        if (!item_group::group_is_defined(entry.group)) {
            debugmsg("Merchant %s has an unknown variable stock group %s", id.c_str(),
                     entry.group.c_str());
        }
    }
}

} // namespace

template <> auto string_id<merchant_definition>::is_valid() const -> bool {
    return definitions.contains(*this);
}

template <> auto string_id<merchant_definition>::obj() const -> const merchant_definition& {
    const auto found = definitions.find(*this);
    if (found != definitions.end()) { return found->second; }
    debugmsg("Invalid merchant definition %s", c_str());
    static const auto empty = merchant_definition{};
    return empty;
}

void merchant_definition::load(const JsonObject& jo) {
    auto def = merchant_definition{};
    def.id = merchant_id(jo.get_string("id"));
    if (def.id.is_empty() || definitions.contains(def.id)) {
        jo.throw_error("Merchant definition requires a unique nonempty id", "id");
    }
    if (jo.has_member("restock_interval")
        && (!read_with_factor(jo, "restock_interval", def.restock_interval, 1_seconds)
            || def.restock_interval <= 0_seconds)) {
        jo.throw_error("Restock interval must be positive", "restock_interval");
    }
    def.stock = load_stock(jo);
    if (jo.has_member("pricing")) { def.pricing = load_merchant_pricing(jo.get_object("pricing")); }
    if (jo.has_member("currency")) {
        const auto currency = jo.get_object("currency");
        currency.read("item", def.currency);
        if (currency.has_member("count")) {
            def.currency_count = currency.get_int("count");
            if (*def.currency_count < 0) {
                currency.throw_error("Currency count cannot be negative", "count");
            }
        }
        currency.read("refuse", def.refused_currencies);
    }
    if (jo.has_member("unlockable_stock")) {
        auto ids = std::set<std::string>{};
        for (const auto value : jo.get_array("unlockable_stock")) {
            const auto entry = value.get_object();
            const auto id = entry.get_string("id");
            if (id.empty() || !ids.insert(id).second) {
                entry.throw_error("Stock unlock requires a unique nonempty id", "id");
            }
            const auto active_only = entry.has_member("active_mission");
            if (active_only == entry.has_member("completed_mission")) {
                entry.throw_error("Specify one of active_mission or completed_mission");
            }
            const auto include_active = entry.get_bool("include_active", false);
            if (active_only && include_active) {
                entry.throw_error("include_active applies to completed_mission", "include_active");
            }
            def.unlocks.push_back({
                .id = id,
                .mission = mission_type_id(
                    entry.get_string(active_only ? "active_mission" : "completed_mission")),
                .active_only = active_only,
                .include_active = include_active,
                .stock = load_stock(entry),
            });
        }
    }
    const auto id = def.id;
    definitions.emplace(id, std::move(def));
}

void merchant_definition::reset() { definitions.clear(); }

void merchant_definition::check_consistency() {
    for (const auto& [id, def] : definitions) { def.check(); }
}

void merchant_definition::check() const {
    check_stock(id, stock);
    for (const auto& unlock : unlocks) {
        if (!unlock.mission.is_valid() || unlock.mission.is_null()) {
            debugmsg("Merchant %s stock unlock %s has an invalid mission %s", id.c_str(), unlock.id,
                     unlock.mission.c_str());
        }
        check_stock(id, unlock.stock);
    }
    if (!currency.is_empty() && !currency.is_valid()) {
        debugmsg("Merchant %s has invalid currency %s", id.c_str(), currency.c_str());
    }
    for (const auto& refused : refused_currencies) {
        if (!refused.is_valid() || refused == currency) {
            debugmsg("Merchant %s has invalid refused currency %s", id.c_str(), currency.c_str());
        }
    }
    for (const auto& [category, rule] : pricing.categories) {
        if (!category.is_valid()) {
            debugmsg("Invalid merchant pricing category %s for %s", category.c_str(), id.c_str());
        }
    }
    for (const auto& [item_id, rule] : pricing.items) {
        if (!item_id.is_valid()) {
            debugmsg("Invalid merchant pricing item %s for %s", item_id.c_str(), id.c_str());
        }
    }
}

auto merchant_stock::generate() const -> std::vector<detached_ptr<item>> {
    auto result = std::vector<detached_ptr<item>>{};
    const auto add = [&](detached_ptr<item> it) {
        if (it->count_by_charges()) {
            for (const auto& stock : result) {
                if (stock->merge_charges(std::move(it))) { return; }
            }
        }
        result.push_back(std::move(it));
    };
    for (const auto* entries : {&regular, &variable}) {
        for (const auto& entry : *entries) {
            for (auto i = 0; i < entry.count; ++i) {
                if (!entry.group.is_empty()) {
                    auto items = item_group::items_from(entry.group, calendar::turn);
                    for (auto& it : items) { add(std::move(it)); }
                } else {
                    auto it = item::spawn(entry.item, calendar::turn);
                    auto& merchandise = *it;
                    auto packaged = item::in_its_container(std::move(it));
                    if (entry.charges) { merchandise.charges = *entry.charges; }
                    add(std::move(packaged));
                }
            }
        }
    }
    return result;
}

auto merchant_unlock::eligible(const avatar& customer) const -> bool {
    const auto matches = [&](const auto* job) { return job->get_type().id == mission; };
    return (!active_only && std::ranges::any_of(customer.get_completed_missions(), matches))
        || ((active_only || include_active)
            && std::ranges::any_of(customer.get_active_missions(), matches));
}
