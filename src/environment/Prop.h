#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <string>

namespace world {
// A static model placed in the world (house, fence, well...). Data only, no GL.
// model: path under assets/, e.g. "buildings/quaternius/house_a.glb".
// position: where the footprint center touches the ground. scale: absolute model scale.
struct Prop {
    std::string id, model;
    glm::vec3 position{0};
    float yaw = 0, scale = 1;
    // Half extents (x, z) in world units before yaw of the area that blocks walking; zero never blocks.
    glm::vec2 footprint{0};
};

// Calls fn(x, z) for every tile the prop's rotated footprint touches (duplicates possible).
template<class Fn>
void ForEachPropTile(const Prop& prop, int gridSize, float tileSize, Fn fn) {
    if (prop.footprint.x <= 0 || prop.footprint.y <= 0) return;
    const float half = gridSize * tileSize * .5f, step = tileSize * .25f;
    const float c = std::cos(prop.yaw), s = std::sin(prop.yaw);
    const int nu = std::max(1, int(std::ceil(2 * prop.footprint.x / step))), nv = std::max(1, int(std::ceil(2 * prop.footprint.y / step)));
    for (int i = 0; i <= nu; ++i) for (int j = 0; j <= nv; ++j) {
        const float u = -prop.footprint.x + 2 * prop.footprint.x * i / nu, v = -prop.footprint.y + 2 * prop.footprint.y * j / nv;
        // Same rotation as glm::rotate about +y.
        const float wx = prop.position.x + u * c + v * s, wz = prop.position.z - u * s + v * c;
        const int x = int(std::floor((wx + half) / tileSize)), z = int(std::floor((wz + half) / tileSize));
        if (x >= 0 && z >= 0 && x < gridSize && z < gridSize) fn(x, z);
    }
}

// Relative asset path with no parent references, ending in a model extension.
inline bool ValidPropModel(const std::string& path) {
    if(path.empty() || path.size() > 256 || path.front() == '/' || path.find("..") != std::string::npos ||
        path.find(':') != std::string::npos || path.find('\\') != std::string::npos) return false;
    if(!std::all_of(path.begin(), path.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '-' || c == '.' || c == '/'; })) return false;
    const auto dot = path.rfind('.');
    if(dot == std::string::npos) return false;
    const auto ext = path.substr(dot);
    return ext == ".glb" || ext == ".gltf" || ext == ".fbx" || ext == ".obj";
}
}
