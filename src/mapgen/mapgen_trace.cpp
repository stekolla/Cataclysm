#include "mapgen/mapgen_trace.h"

#include "item.h"
#include "json.h"
#include "mapgen/mapgen_constructor.h"

#include <algorithm>
#include <array>
#include <utility>

namespace mapgen_trace {
namespace {
constexpr size_t max_events = 20000;
constexpr size_t max_context = 16;
thread_local segment_scope* active_segment = nullptr;
thread_local source_scope* active_source = nullptr;

auto category_name(category value) -> const char* {
    switch (value) {
        case category::terrain:
            return "terrain";
        case category::furniture:
            return "furniture";
        case category::loot:
            return "loot";
        case category::encounters:
            return "encounters";
    }
    return "unknown";
}

template <typename Coord> auto xyz(const Coord& p) -> std::array<int, 3> {
    return {p.x(), p.y(), p.z()};
}
} // namespace

segment_scope::segment_scope(capture* trace, const tripoint_abs_omt& origin): origin_(origin) {
    if (!trace || (trace->position && project_to<coords::omt>(*trace->position) != origin)) {
        return;
    }
    index_ = trace->segments.size();
    trace->segments.push_back({origin, {}});
    trace_ = trace;
    previous_ = std::exchange(active_segment, this);
    previous_source_ = std::exchange(active_source, nullptr);
}

segment_scope::~segment_scope() {
    if (!trace_) { return; }
    active_segment = previous_;
    active_source = previous_source_;
    trace_->dropped += dropped_;
    trace_->event_count += trace_->segments[index_].events.size();
}

source_scope::source_scope(source provenance): provenance_(provenance) {
    if (active_segment) {
        previous_ = std::exchange(active_source, this);
        active_ = true;
    }
}

source_scope::~source_scope() {
    if (active_) { active_source = previous_; }
}

auto enabled(const mapgen_constructor& map, category kind) -> bool {
    return active_segment && (active_segment->trace_->categories & static_cast<unsigned>(kind))
        && map.get_abs_omt() == active_segment->origin_;
}

void rotate(const mapgen_constructor& map, int turns) {
    if (!active_segment || map.get_abs_omt() != active_segment->origin_) { return; }
    for (auto& change : active_segment->trace_->segments[active_segment->index_].events) {
        if (change.position.x() < 0 || change.position.x() >= 2 * SEEX || change.position.y() < 0
            || change.position.y() >= 2 * SEEY) {
            continue;
        }
        change.position = change.position.rotate(turns, {2 * SEEX, 2 * SEEY});
        change.rotation = (change.rotation + turns + 4) % 4;
    }
}

void record(const mapgen_constructor& map, event change) {
    if (!enabled(map, change.kind)) { return; }
    auto& segment = *active_segment;
    auto& events = segment.trace_->segments[segment.index_].events;
    if (segment.trace_->event_count + events.size() >= max_events) {
        ++segment.dropped_;
        return;
    }
    change.authored_position = change.position;
    bool definition = false;
    for (auto* at = active_source; at; at = at->previous_) {
        const auto& provenance = at->provenance_;
        if (!provenance.id.empty() && change.mapgen.size() < max_context) {
            change.mapgen.emplace_back(provenance.id);
        }
        if (definition) { continue; }
        if (change.operation.empty()) { change.operation = provenance.operation; }
        if (change.source_path.empty() && provenance.path) {
            change.source_path = *provenance.path;
            change.source_offset = provenance.source_offset;
        }
        if (change.symbol.empty()) {
            change.symbol = provenance.symbol;
            change.palette = provenance.palette;
        }
        if (change.group.empty()) { change.group = provenance.group; }
        if (provenance.definition) {
            definition = true;
            change.offset = provenance.offset;
            change.nested_rotation = provenance.rotation;
        }
    }
    std::ranges::reverse(change.mapgen);
    events.push_back(std::move(change));
}

void record_item(const mapgen_constructor& map, const point_omt_ms& p, const item& value) {
    if (!enabled(map, category::loot)) { return; }
    const auto put =
        [&](const auto& recurse, const item& selected, const char* storage,
            const std::string& container) -> void {
        record(
            map,
            {.position = p,
             .kind = category::loot,
             .value = selected.typeId().str(),
             .storage = storage,
             .container = container,
             .count = 1,
             .charges = selected.charges});
        for (const auto* child : selected.contents.all_items_top()) {
            recurse(recurse, *child, "item", selected.typeId().str());
        }
    };
    put(put, value, map.furn(p).id().is_null() ? "map" : "furniture", {});
}

void capture::write(JsonOut& out) const {
    out.member("dropped", dropped);
    out.member("attribution", "partial");
    out.member("events");
    out.start_array();
    size_t sequence = 0;
    for (const auto& segment : segments) {
        for (const auto& entry : segment.events) {
            ++sequence;
            const auto p = project_combine(segment.origin, entry.position);
            if (position && p != *position) { continue; }
            out.start_object();
            out.member("sequence", sequence);
            out.member("position", xyz(p));
            out.member("segment", xyz(segment.origin));
            out.member("pre_rotation_position",
                       std::array{entry.authored_position.x(), entry.authored_position.y()});
            out.member("category", category_name(entry.kind));
            out.member("value", entry.value);
            if (!entry.previous.empty()) { out.member("previous", entry.previous); }
            if (!entry.operation.empty()) { out.member("operation", entry.operation); }
            if (!entry.mapgen.empty()) { out.member("mapgen", entry.mapgen); }
            if (!entry.source_path.empty()) {
                out.member("source_path", entry.source_path);
                if (entry.source_offset >= 0) { out.member("source_offset", entry.source_offset); }
            }
            if (!entry.palette.empty()) { out.member("palette", entry.palette); }
            if (!entry.symbol.empty()) { out.member("symbol", entry.symbol); }
            if (!entry.group.empty()) { out.member("group", entry.group); }
            if (entry.rotation != 0) { out.member("rotation", entry.rotation * 90); }
            if (entry.offset != point_rel_ms::zero()) {
                out.member("offset", std::array{entry.offset.x(), entry.offset.y()});
            }
            if (entry.nested_rotation != 0) {
                out.member("nested_rotation", entry.nested_rotation * 90);
            }
            if (entry.kind == category::loot) {
                out.member("storage", entry.storage);
                if (!entry.container.empty()) { out.member("container", entry.container); }
                out.member("charges", entry.charges);
            }
            if (entry.count != 0) { out.member("count", entry.count); }
            out.end_object();
        }
    }
    out.end_array();
}

} // namespace mapgen_trace
