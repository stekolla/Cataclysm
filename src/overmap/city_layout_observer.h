#pragma once

#include <functional>
#include <vector>

class overmap;

namespace citygen {
struct neighborhood;
struct settlement_plan;
enum class layout_stage { districts, streets, complete };
using layout_observer = std::function<
    void(const overmap&, layout_stage, const std::vector<settlement_plan>&,
         const std::vector<neighborhood>&)>;
extern thread_local layout_observer observe_layout;
} // namespace citygen
