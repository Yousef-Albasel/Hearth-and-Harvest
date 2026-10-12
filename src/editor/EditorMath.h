#pragma once
#include "engine/aabb.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace EditorMath {
inline glm::vec3 ViewRay(glm::vec2 uv, const glm::mat4& view, const glm::mat4& projection) {
    const auto inverse = glm::inverse(projection * view);
    auto nearPoint = inverse * glm::vec4(uv.x * 2 - 1, 1 - uv.y * 2, -1, 1);
    auto farPoint = inverse * glm::vec4(uv.x * 2 - 1, 1 - uv.y * 2, 1, 1);
    return glm::normalize(glm::vec3(farPoint / farPoint.w - nearPoint / nearPoint.w));
}
inline bool RayBox(glm::vec3 origin, glm::vec3 ray, const AABB& bounds) {
    float lo = 0, hi = std::numeric_limits<float>::max();
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(ray[axis]) < 1.e-6f) {
            if (origin[axis] < bounds.min[axis] || origin[axis] > bounds.max[axis]) return false;
        } else {
            float a = (bounds.min[axis] - origin[axis]) / ray[axis];
            float b = (bounds.max[axis] - origin[axis]) / ray[axis];
            if (a > b) std::swap(a, b);
            lo = std::max(lo, a); hi = std::min(hi, b);
            if (lo > hi) return false;
        }
    }
    return true;
}
}
