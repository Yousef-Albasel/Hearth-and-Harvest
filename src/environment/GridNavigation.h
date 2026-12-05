#pragma once
#include "Tile.h"
#include <algorithm>
#include <cmath>

namespace navigation {
// Sweep an XZ segment against blocked cells, expanded by an agent's radius.
// Used by both the live terrain and detached agent observations. No GPU dependency.
template<class TileLookup>
bool CanTraverse(int count, float size, TileLookup tileAt, glm::vec3 from, glm::vec3 to, float radius = 0) {
    if(!std::isfinite(radius) || radius < 0) return false;
    const float half = count * size * .5f;
    for(float v : {from.x, from.z, to.x, to.z})
        if(!std::isfinite(v) || std::abs(v) + radius > half) return false;
    const glm::vec2 start(from.x, from.z), end(to.x, to.z), delta = end - start;
    const auto lower = glm::min(start, end) - radius;
    const auto upper = glm::max(start, end) + radius;
    // Include touching cells on both sides of a grid boundary.
    const int minX = std::max(0, int(std::floor((lower.x + half) / size)) - 1);
    const int minZ = std::max(0, int(std::floor((lower.y + half) / size)) - 1);
    const int maxX = std::min(count - 1, int(std::floor((upper.x + half) / size)));
    const int maxZ = std::min(count - 1, int(std::floor((upper.y + half) / size)));
    for(int z = minZ; z <= maxZ; ++z) for(int x = minX; x <= maxX; ++x) {
        if(tileAt(x, z)->IsWalkable()) continue;
        const glm::vec2 lo(-half + x * size - radius, -half + z * size - radius);
        const auto hi = lo + size + 2 * radius;
        float enter = 0, leave = 1;
        for(int axis = 0; axis < 2; ++axis) {
            if(std::abs(delta[axis]) < 1.e-7f) {
                if(start[axis] < lo[axis] || start[axis] > hi[axis]) { enter = 2; break; }
            } else {
                const float a = (lo[axis] - start[axis]) / delta[axis];
                const float b = (hi[axis] - start[axis]) / delta[axis];
                enter = std::max(enter, std::min(a, b)); leave = std::min(leave, std::max(a, b));
            }
        }
        if(enter <= leave) return false;
    }
    return true;
}
}
