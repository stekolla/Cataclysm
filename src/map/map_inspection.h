#pragma once

#include "coordinates.h"

#include <optional>
#include <string>
#include <vector>

class JsonOut;
class mapgen_constructor;
class vehicle;
class mapbuffer;
class overmapbuffer;
struct furn_t;
struct ter_t;

namespace mapgen_trace {
struct capture;
} // namespace mapgen_trace

namespace map_inspection {

constexpr int max_segments = 256;
enum class access { resident, existing, generate_missing };

struct site {
    tripoint_abs_omt origin;
    int rotation;
    std::vector<tripoint_abs_omt> segments;
};

struct context {
    std::string mode;
    std::string location;
    unsigned int seed;
    bool live = false;
};

void write_visual(JsonOut& out, mapgen_constructor& map, const point_omt_ms& p);
void write_parts(JsonOut& out, vehicle& veh);
void write_generation(
    JsonOut& out, const context& capture, const std::optional<tripoint_abs_omt>& origin = {},
    int rotation = -1, const std::string& dimension = {});
void write_map(
    JsonOut& out, overmapbuffer& overmaps, mapbuffer& maps, const context& capture, site location,
    access policy, mapgen_trace::capture* trace = nullptr);
auto find_site(overmapbuffer& buffer, const tripoint_abs_omt& anchor, bool allow_estimate = true)
    -> site;
auto door_state(const ter_t& terrain, const furn_t& furniture) -> const char*;

} // namespace map_inspection
