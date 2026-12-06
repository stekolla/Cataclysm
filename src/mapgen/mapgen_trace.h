#pragma once

#include "coordinates.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

class JsonOut;
class item;
class mapgen_constructor;

namespace mapgen_trace {

class source_scope;

enum class category : unsigned { terrain = 1, furniture = 2, loot = 4, encounters = 8 };

struct event {
    point_omt_ms position;
    point_omt_ms authored_position = point_omt_ms::zero();
    category kind;
    std::string previous = {};
    std::string value;
    std::string operation = {};
    std::string source_path = {};
    std::string palette = {};
    std::string symbol = {};
    std::string group = {};
    std::string storage = {};
    std::string container = {};
    std::vector<std::string> mapgen = {};
    point_rel_ms offset = point_rel_ms::zero();
    int nested_rotation = 0;
    int rotation = 0;
    int count = 0;
    int charges = 0;
    int source_offset = -1;
};

struct capture {
    unsigned categories;
    std::optional<tripoint_rel_ms> relative;
    std::optional<tripoint_abs_ms> position;
    struct segment {
        tripoint_abs_omt origin;
        std::vector<event> events;
    };
    std::vector<segment> segments;
    size_t event_count = 0;
    size_t dropped = 0;

    void write(JsonOut& out) const;
};

// Explicit synchronous capture of one OMT. Worker threads do not inherit it.
class segment_scope {
public:
    segment_scope(capture* trace, const tripoint_abs_omt& origin);
    ~segment_scope();
    segment_scope(const segment_scope&) = delete;
    auto operator=(const segment_scope&) -> segment_scope& = delete;

private:
    friend class source_scope;
    friend auto enabled(const mapgen_constructor&, category) -> bool;
    friend void rotate(const mapgen_constructor&, int);
    friend void record(const mapgen_constructor&, event);
    capture* trace_ = nullptr;
    segment_scope* previous_ = nullptr;
    source_scope* previous_source_ = nullptr;
    tripoint_abs_omt origin_;
    size_t index_ = 0;
    size_t dropped_ = 0;
};

struct source {
    std::string_view operation = {};
    std::string_view id = {};
    const std::string* path = nullptr;
    int source_offset = -1;
    std::string_view palette = {};
    std::string_view symbol = {};
    std::string_view group = {};
    point_rel_ms offset = point_rel_ms::zero();
    int rotation = 0;
    bool definition = false;
};

class source_scope {
public:
    explicit source_scope(source provenance);
    ~source_scope();
    source_scope(const source_scope&) = delete;
    auto operator=(const source_scope&) -> source_scope& = delete;

private:
    friend void record(const mapgen_constructor&, event);
    source provenance_;
    source_scope* previous_ = nullptr;
    bool active_ = false;
};

auto enabled(const mapgen_constructor& map, category kind) -> bool;
void rotate(const mapgen_constructor& map, int turns);
void record(const mapgen_constructor& map, event change);
void record_item(const mapgen_constructor& map, const point_omt_ms& p, const item& value);

} // namespace mapgen_trace
