#pragma once
#include "Tile.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <vector>

// A* on the tile grid. Data only (no GL), so the live Farm and WorldQuery share it.
// tileAt(x, z) returns const Tile* for 0 <= x, z < count.
namespace navigation {
// Cost to enter a tile: tileSize * traversalCost, farm soil 1.5x so walkers prefer paths and grass.
inline float EnterCost(const Tile& tile, float tileSize, bool diagonal) {
    return tileSize * tile.traversalCost * (tile.IsFarm() ? 1.5f : 1.0f) * (diagonal ? 1.41421356f : 1.0f);
}

// Tiles from start to goal inclusive (8 neighbours, no corner cutting). Empty when unreachable.
// The start tile may itself be unwalkable (an agent standing at an edge); the goal must be walkable.
template<class TileLookup>
std::vector<glm::ivec2> FindTilePath(int count, float tileSize, TileLookup tileAt, glm::ivec2 start, glm::ivec2 goal) {
    const auto inside = [&](glm::ivec2 p) { return p.x >= 0 && p.y >= 0 && p.x < count && p.y < count; };
    if (!inside(start) || !inside(goal) || !tileAt(goal.x, goal.y)->IsWalkable()) return {};
    if (start == goal) return {start};
    const auto index = [&](glm::ivec2 p) { return p.y * count + p.x; };
    std::vector<float> cost(size_t(count) * count, INFINITY);
    std::vector<int> parent(size_t(count) * count, -1);
    std::vector<char> closed(size_t(count) * count, 0);
    // Admissible heuristic: octile distance at the cheapest allowed cost (traversalCost >= 0.1).
    const auto heuristic = [&](glm::ivec2 p) {
        const int dx = std::abs(p.x - goal.x), dz = std::abs(p.y - goal.y);
        return tileSize * .1f * (std::max(dx, dz) + .41421356f * std::min(dx, dz));
    };
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    cost[index(start)] = 0;
    open.push({heuristic(start), index(start)});
    while (!open.empty()) {
        const int current = open.top().second; open.pop();
        if (closed[current]) continue;
        closed[current] = 1;
        const glm::ivec2 p(current % count, current / count);
        if (p == goal) break;
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dz) continue;
            const glm::ivec2 n(p.x + dx, p.y + dz);
            if (!inside(n) || closed[index(n)]) continue;
            const Tile& tile = *tileAt(n.x, n.y);
            if (!tile.IsWalkable()) continue;
            const bool diagonal = dx && dz;
            // No corner cutting: both orthogonal neighbours of a diagonal step must be walkable.
            if (diagonal && (!tileAt(p.x + dx, p.y)->IsWalkable() || !tileAt(p.x, p.y + dz)->IsWalkable())) continue;
            const float next = cost[current] + EnterCost(tile, tileSize, diagonal);
            if (next < cost[index(n)]) {
                cost[index(n)] = next; parent[index(n)] = current;
                open.push({next + heuristic(n), index(n)});
            }
        }
    }
    if (!closed[index(goal)]) return {};
    std::vector<glm::ivec2> path;
    for (int i = index(goal); i != -1; i = parent[i]) path.push_back({i % count, i / count});
    std::reverse(path.begin(), path.end());
    return path;
}

// 1 for every tile reachable from start (same movement rules as FindTilePath).
template<class TileLookup>
std::vector<char> ReachableTiles(int count, TileLookup tileAt, glm::ivec2 start) {
    std::vector<char> seen(size_t(count) * count, 0);
    if (start.x < 0 || start.y < 0 || start.x >= count || start.y >= count) return seen;
    std::vector<glm::ivec2> stack{start};
    seen[start.y * count + start.x] = 1;
    while (!stack.empty()) {
        const auto p = stack.back(); stack.pop_back();
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            const glm::ivec2 n(p.x + dx, p.y + dz);
            if ((!dx && !dz) || n.x < 0 || n.y < 0 || n.x >= count || n.y >= count || seen[n.y * count + n.x]) continue;
            if (!tileAt(n.x, n.y)->IsWalkable()) continue;
            if (dx && dz && (!tileAt(p.x + dx, p.y)->IsWalkable() || !tileAt(p.x, p.y + dz)->IsWalkable())) continue;
            seen[n.y * count + n.x] = 1;
            stack.push_back(n);
        }
    }
    return seen;
}
}
