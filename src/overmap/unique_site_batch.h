#pragma once

#include <cstddef>
#include <memory>

namespace overmap_unique_sites {

struct batch;
auto make_batch() -> std::shared_ptr<batch>;
auto plan_count(const batch* cache = nullptr) -> std::size_t;
void reset_world_cache();

class scoped_batch {
public:
    explicit scoped_batch(batch* active);
    ~scoped_batch();

    scoped_batch(const scoped_batch&) = delete;
    auto operator=(const scoped_batch&) -> scoped_batch& = delete;

private:
    batch* previous;
};

} // namespace overmap_unique_sites
