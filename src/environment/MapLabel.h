#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <string>

namespace world {
struct MapLabel {
    std::string id, name;
    glm::vec3 center{0};
};

// Names are UTF-8, limited by bytes to match the editor's input buffer.
inline bool ValidLabelContent(const std::string& name, glm::vec3 center, float halfSize) {
    return !name.empty() && name.size() <= 128 &&
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c > ' '; }) &&
        std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; }) &&
        std::isfinite(center.x) && std::isfinite(center.y) && std::isfinite(center.z) &&
        std::abs(center.x) <= halfSize && std::abs(center.z) <= halfSize && center.y == 0;
}
}
