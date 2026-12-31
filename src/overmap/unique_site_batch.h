#pragma once

#include "coordinates.h"
#include "string_id.h"
#include "type_id.h"

#include <cstddef>
#include <map>
#include <memory>

class JsonIn;
class JsonOut;

namespace overmap_unique_sites {

struct batch;
auto make_batch() -> std::shared_ptr<batch>;
auto primary_cache() -> batch*;
auto plan_count(const batch* cache = nullptr) -> std::size_t;
void reset_world_cache();
void retry_placements();
void serialize_primary(JsonOut& out, unsigned int seed);
void deserialize_primary(JsonIn& in);
auto primary_origins(unsigned int seed) -> std::map<overmap_special_id, tripoint_abs_omt>;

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
