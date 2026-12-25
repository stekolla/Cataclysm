#pragma once

#include <memory>

namespace overmap_unique_sites {

struct batch;
auto make_batch() -> std::shared_ptr<batch>;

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
