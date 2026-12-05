#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

// Solid shapes on the ground plane (x, z) that walkers slide along: oriented boxes for buildings
// and fence segments, circles for tree trunks, rocks and barrels. Data only, no GL.
// Tile Blocked flags still drive A* planning; movement is resolved against these shapes.
struct Collider {
    glm::vec2 center{0};
    glm::vec2 half{0};  // box half extents before yaw; zero for a circle
    float yaw = 0;      // same rotation as glm::rotate about +y
    float radius = 0;   // circle radius; zero for a box
};

class ColliderWorld {
public:
    void Clear() { shapes.clear(); cells.clear(); }
    void Add(const Collider& c) {
        const int index = int(shapes.size());
        shapes.push_back(c);
        const float reach = c.radius > 0 ? c.radius : glm::length(c.half);
        const glm::ivec2 lo = Cell(c.center - reach), hi = Cell(c.center + reach);
        for (int z = lo.y; z <= hi.y; ++z) for (int x = lo.x; x <= hi.x; ++x) cells[Key(x, z)].push_back(index);
    }
    size_t Size() const { return shapes.size(); }

    // Pushes a circle (walker at p with radius r) out of every shape it overlaps, a few passes so
    // corners settle. Movement into a wall loses only the part along the wall's normal: it slides.
    glm::vec2 Resolve(glm::vec2 p, float r) const {
        for (int pass = 0; pass < 4; ++pass) {
            bool moved = false;
            const glm::ivec2 lo = Cell(p - r), hi = Cell(p + r);
            for (int z = lo.y; z <= hi.y; ++z) for (int x = lo.x; x <= hi.x; ++x) {
                const auto it = cells.find(Key(x, z));
                if (it == cells.end()) continue;
                for (int index : it->second) {
                    const glm::vec2 push = Penetration(shapes[index], p, r);
                    if (push.x != 0 || push.y != 0) { p += push; moved = true; }
                }
            }
            if (!moved) break;
        }
        return p;
    }

private:
    static constexpr float cellSize = 4.0f;
    std::vector<Collider> shapes;
    std::unordered_map<long long, std::vector<int>> cells;

    static glm::ivec2 Cell(glm::vec2 p) { return {int(std::floor(p.x / cellSize)), int(std::floor(p.y / cellSize))}; }
    static long long Key(int x, int z) { return (long long)(x + 100000) * 200003LL + (z + 100000); }

    // Smallest move that takes the circle out of the shape (zero when they don't touch).
    static glm::vec2 Penetration(const Collider& c, glm::vec2 p, float r) {
        if (c.radius > 0) {
            const glm::vec2 d = p - c.center;
            const float dist = glm::length(d), overlap = c.radius + r - dist;
            if (overlap <= 0) return glm::vec2(0);
            return dist > 1e-5f ? d / dist * overlap : glm::vec2(overlap, 0);
        }
        // Into the box's frame: inverse of wx = x*cos + z*sin, wz = -x*sin + z*cos.
        const float cs = std::cos(c.yaw), sn = std::sin(c.yaw);
        const glm::vec2 d = p - c.center;
        const glm::vec2 local{d.x * cs - d.y * sn, d.x * sn + d.y * cs};
        const glm::vec2 nearest = glm::clamp(local, -c.half, c.half);
        glm::vec2 push;
        if (nearest != local) { // centre outside the box: push away from the closest point
            const glm::vec2 out = local - nearest;
            const float dist = glm::length(out);
            if (dist >= r) return glm::vec2(0);
            push = out / dist * (r - dist);
        } else { // centre inside: leave through the nearest face
            const float dx = c.half.x - std::abs(local.x), dz = c.half.y - std::abs(local.y);
            push = dx < dz ? glm::vec2((local.x < 0 ? -1 : 1) * (dx + r), 0) : glm::vec2(0, (local.y < 0 ? -1 : 1) * (dz + r));
        }
        // Back to world space.
        return {push.x * cs + push.y * sn, -push.x * sn + push.y * cs};
    }
};

// Soft separation between two walkers (player and NPCs): each moves half the overlap, scaled by
// strength (0..1) so crowds ease apart instead of snapping.
inline void SeparateWalkers(glm::vec2& a, float ra, glm::vec2& b, float rb, float strength = .5f) {
    const glm::vec2 d = b - a;
    const float dist = glm::length(d), overlap = ra + rb - dist;
    if (overlap <= 0) return;
    const glm::vec2 n = dist > 1e-5f ? d / dist : glm::vec2(1, 0);
    a -= n * overlap * .5f * strength;
    b += n * overlap * .5f * strength;
}
