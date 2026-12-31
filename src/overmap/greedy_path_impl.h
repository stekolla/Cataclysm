#pragma once

#include "simple_pathfinding.h"

#include <queue>
#include <tuple>
#include <vector>

namespace pf::detail {

struct point_node {
    point pos;
    om_direction::type dir;
    int priority;

    point_node(point pos, om_direction::type dir, int priority = 0)
        : pos(pos),
          dir(dir),
          priority(priority) {}
    // Operator overload required by priority queue interface.
    auto operator<(const point_node& n) const -> bool {
        return std::tie(priority, pos.x, pos.y) > std::tie(n.priority, n.pos.x, n.pos.y);
    }
};

// Keep the scoring function concrete in hot generation loops. Queue ordering
// stays in raw coordinates for both typed and untyped callers.
template <typename Point>
auto greedy_path(
    point source, point dest, point max, const auto& scorer, search_work* work = nullptr)
    -> directed_path<Point> {
    using Node = point_node;
    const auto inbounds = [max](point p) {
        return p.x >= 0 && p.x < max.x && p.y >= 0 && p.y < max.y;
    };
    const auto map_index = [max](point p) { return p.y * max.x + p.x; };

    directed_path<Point> res;
    if (source == dest) { return res; }
    if (!inbounds(source) || !inbounds(dest)) { return res; }
    const Node first_node(source, om_direction::type::invalid, 1000);
    if (scorer(directed_node<Point>(Point(first_node.pos), first_node.dir), std::nullopt).node_cost
        < 0) {
        return res;
    }
    const size_t map_size = static_cast<size_t>(max.x * max.y);
    std::vector<bool> closed(map_size, false);
    std::vector<int> open(map_size, 0);
    std::vector<short> dirs(map_size, 0);
    std::priority_queue<Node, std::vector<Node>> nodes;

    nodes.push(first_node);
    open[map_index(source)] = first_node.priority;
    while (!nodes.empty()) {
        const Node mn(nodes.top());
        nodes.pop();
        const auto index = map_index(mn.pos);
        if (closed[index] || open[index] != mn.priority) { continue; }
        if (work && work->expanded++ == work->limit) {
            --work->expanded;
            break;
        }
        // mark it visited
        closed[index] = true;
        // if we've reached the end, draw the path and return
        if (mn.pos == dest) {
            point p = mn.pos;
            while (p != source) {
                const int n = map_index(p);
                const om_direction::type dir = static_cast<om_direction::type>(dirs[n]);
                res.nodes.emplace_back(Point(p), dir);
                p += om_direction::displace(dir);
            }
            res.nodes.emplace_back(Point(p));
            return res;
        }
        for (om_direction::type dir : om_direction::all) {
            const point p = mn.pos + om_direction::displace(dir);
            const int n = map_index(p);
            // don't allow out of bounds or already traversed tiles
            if (!inbounds(p) || closed[n]) { continue; }
            const node_score score = scorer(
                directed_node<Point>(Point(p), dir), directed_node<Point>(Point(mn.pos), mn.dir));
            if (score.node_cost < 0) { continue; }
            const int priority = score.node_cost + score.estimated_dest_cost;
            // record direction to shortest path
            if (open[n] == 0 || open[n] > priority) {
                dirs[n] = (static_cast<int>(dir) + 2) % 4;
                open[n] = priority;
                nodes.emplace(p, dir, priority);
            }
        }
    }
    return res;
}

} // namespace pf::detail
