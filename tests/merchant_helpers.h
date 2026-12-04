#pragma once

#include "npc.h"

inline auto commercial_count(const npc& merchant, const itype_id& type) -> int {
    auto count = 0;
    for (const auto* stock : merchant.commercial_items()) {
        stock->visit_items([&](const item* it) {
            if (it->typeId() == type) { count += it->count(); }
            return VisitResponse::NEXT;
        });
    }
    return count;
}
